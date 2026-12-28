/* OpenRAC for PS5: start-up code. SPDX-License-Identifier: GPL-3.0-or-later
 * OpenRAC's own main is linked as openrac_main and gets the arguments its launcher would give it.
 * The start-up order and system calls follow RUFFLE5's shell/main.c (GPL-3.0-or-later). */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <pthread_np.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <time.h>
#include <ucontext.h>
#include <unistd.h>

#define DATA_DIR "/data/openrac"
#define CODE_SPAN 0x40000000ull
#ifndef PORT_BUILD
#define PORT_BUILD "?"
#endif

void ps5_fp_ieee(void);
int32_t sceAgcInit(uint32_t version);
int sceSystemServiceHideSplashScreen(void);
int sceSystemServiceLoadExec(const char *path, char *const argv[]);
void *vk_icdGetInstanceProcAddr(void *instance, const char *name);
int openrac_main(int argc, char **argv);
int ps5_import_count(void);
const char *ps5_import_null(int i);
void ps5_speed_start(void);

/* SDL's PS5 video part takes the driver from here */
const void *ps5_vk_get_instance_proc_addr(void) { return (const void *)vk_icdGetInstanceProcAddr; }

typedef struct { char head[45]; char message[3075]; } notify_t;
int sceKernelSendNotificationRequest(int, notify_t *, size_t, int);
static void toast(const char *msg)
{
    static notify_t r;
    memset(&r, 0, sizeof r);
    strncpy(r.message, msg, sizeof r.message - 1);
    sceKernelSendNotificationRequest(0, &r, sizeof r, 0);
}

/* What the program writes to descriptors 1 and 2 goes to stderr.txt (the console refuses dup2; linked with --wrap). */
static int g_errfd = -1;
ssize_t __real_write(int fd, const void *p, size_t n);
ssize_t __real_writev(int fd, const struct iovec *v, int n);
static int out_fd(int fd) { return (fd == 1 || fd == 2) && g_errfd >= 0 ? g_errfd : fd; }
ssize_t __wrap_write(int fd, const void *p, size_t n) { return __real_write(out_fd(fd), p, n); }
ssize_t __wrap_writev(int fd, const struct iovec *v, int n) { return __real_writev(out_fd(fd), v, n); }

static int g_log = -1;
static void say(const char *fmt, ...)
{
    char b[600];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(b, sizeof b - 1, fmt, ap);
    va_end(ap);
    if (n < 0 || g_log < 0) return;
    if (n > (int)sizeof b - 2) n = (int)sizeof b - 2;
    b[n++] = '\n';
    __real_write(g_log, b, (size_t)n);
}
/* the kit's name-lookup code logs through this */
void evo_boot_log(const char *fmt, ...) { (void)fmt; }

/* ---- crashes. OpenRAC writes a report of its own; first crash.txt gets the signal, the place and the calls that led
 * there, as distances from main() (tools/crash.py turns them into names). Only write(): the program's state is unknown. */
int main(void);
static struct sigaction g_next[32];

static void put(int fd, const char *name, uint64_t v)
{
    char b[64];
    int n = 0;
    while (name[n] && n < 40) { b[n] = name[n]; n++; }
    b[n++] = '0'; b[n++] = 'x';
    for (int i = 60; i >= 0; i -= 4) b[n++] = "0123456789abcdef"[(v >> i) & 15];
    b[n++] = '\n';
    __real_write(fd, b, (size_t)n);
}

static void on_crash(int sig, siginfo_t *si, void *ctx)
{
    static volatile int once;
    if (!once++) {
        const mcontext_t *m = &((ucontext_t *)ctx)->uc_mcontext;
        const uint64_t at = (uint64_t)(uintptr_t)&main;
        int fd = open(DATA_DIR "/crash.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
        if (fd < 0) fd = g_errfd;
        put(fd, "signal ", (uint64_t)sig);
        put(fd, "address ", (uint64_t)(uintptr_t)si->si_addr);
        put(fd, "main ", at);
        put(fd, "rip ", (uint64_t)m->mc_rip);
        put(fd, "rsp ", (uint64_t)m->mc_rsp);
        put(fd, "rip-main ", (uint64_t)m->mc_rip - at);
        const uint64_t *sp = (const uint64_t *)(uintptr_t)(m->mc_rsp & ~7ull);
        for (int i = 0, found = 0; i < 4096 && found < 64; i++) {
            uint64_t d = sp[i] - at + CODE_SPAN;    /* code before main too */
            if (d < 2 * CODE_SPAN) { put(fd, "call ", sp[i] - at); found++; }
        }
        fsync(fd);
        toast("OpenRAC crashed. Please send crash.txt, start.txt and stderr.txt from /data/openrac");
    }
    if (sig < 32 && g_next[sig].sa_sigaction) g_next[sig].sa_sigaction(sig, si, ctx);
    _exit(3);
}

int __real_sigaction(int sig, const struct sigaction *act, struct sigaction *old);
static int is_fault(int s) { return s == SIGSEGV || s == SIGBUS || s == SIGILL || s == SIGFPE || s == SIGABRT || s == SIGSYS || s == SIGTRAP; }
/* the program's own handlers for these run after on_crash */
int __wrap_sigaction(int sig, const struct sigaction *act, struct sigaction *old)
{
    if (!is_fault(sig)) return __real_sigaction(sig, act, old);
    if (old) *old = g_next[sig];
    if (act) {
        g_next[sig] = *act;
        if (!(act->sa_flags & SA_SIGINFO)) g_next[sig].sa_sigaction = NULL;    /* SIG_DFL, SIG_IGN */
    }
    return 0;
}

static void crash_setup(void)
{
    static char stack[65536] __attribute__((aligned(16)));
    stack_t ss = {.ss_sp = stack, .ss_size = sizeof stack, .ss_flags = 0};
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_crash;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    unlink(DATA_DIR "/crash.txt");
    int bad = sigaltstack(&ss, NULL) != 0;
    for (int s = 1; s < 32; s++) if (is_fault(s)) bad += __real_sigaction(s, &sa, NULL) != 0;
    say("crash report: %s", bad ? "not fully available" : "on");
}

/* ---- the end: exit() runs the program's own handlers, then this one, and the system closes the app (going on past it can
 * crash while driver threads run) */
static void leave(int seconds)
{
    const struct timespec wait = {seconds, 100000000L}, ten = {10, 0};
    fsync(g_log);
    nanosleep(&wait, NULL);
    sceSystemServiceLoadExec("exit", NULL);
    nanosleep(&ten, NULL);
}
static void at_end(void) { say("finished"); leave(1); }

void __real_exit(int code) __attribute__((noreturn));
void __wrap_exit(int code) __attribute__((noreturn));
void __wrap_exit(int code)
{
    say("exit code %d", code);
    if (code) toast("OpenRAC stopped with an error. Please send start.txt and stderr.txt from /data/openrac");
    __real_exit(code);
}

/* ---- which game */
/* set by link.sh from the program's name, openrac-<game>-<version>, as OpenRAC names its own */
#ifndef GAME
#define GAME "rac1"
#define GAME_VERSION "ntsc"
#endif

static int exists(const char *path) { struct stat s; int ok = stat(path, &s) == 0; say("%s %s", ok ? "found:  " : "missing:", path); return ok; }

struct run { int argc; char *argv[16]; };
static void *game_thread(void *p)
{
    struct run *r = p;
    pthread_set_name_np(pthread_self(), "ee");
    ps5_fp_ieee();
    int rc = openrac_main(r->argc, r->argv);
    say("the game ended with %d", rc);
    exit(rc);
}

int main(void)
{
    ps5_fp_ieee();
    mkdir(DATA_DIR, 0777);
    g_log = open(DATA_DIR "/start.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    g_errfd = open(DATA_DIR "/stderr.txt", O_WRONLY | O_CREAT | O_TRUNC, 0666);
    setvbuf(stderr, NULL, _IONBF, 0);
    say("OpenRAC for PS5, build " PORT_BUILD ", " GAME "-" GAME_VERSION);
    crash_setup();
    int missing = 0;
    for (int i = 0; i < ps5_import_count(); i++) {
        const char *n = ps5_import_null(i);
        if (n) { missing++; say("missing on this console: %s", n); }
    }
    say("%d system functions checked, %d missing", ps5_import_count(), missing);
    say("graphics init = 0x%08x", (unsigned)sceAgcInit(8));

    char data[200], file[300], levels[300], probes[300], program[64];
    snprintf(data, sizeof data, DATA_DIR "/active/%s/data", GAME);
    snprintf(file, sizeof file, "%s/iso_data/%s/sectors.tsv", data, GAME);
    snprintf(levels, sizeof levels, "%s/port/%s", data, GAME_VERSION);
    const int have = exists(file) + exists(levels);
    if (have < 2) {
        toast("OpenRAC needs the game folder made by OpenRAC on your PC: copy its active folder to /data/openrac");
        say("hide splash = 0x%08x", (unsigned)sceSystemServiceHideSplashScreen());
        leave(8);
        return 1;
    }
    /* OpenRAC keeps saves, settings and controls in <XDG_DATA_HOME>/openrac */
    setenv("XDG_DATA_HOME", "/data", 1);
    setenv("HOME", DATA_DIR, 1);
    setenv("TMPDIR", DATA_DIR "/tmp", 1);
    mkdir(DATA_DIR "/tmp", 0777);
    if (chdir(DATA_DIR) != 0) say("chdir: %d", errno);
    atexit(at_end);
    ps5_speed_start();
    say("hide splash = 0x%08x", (unsigned)sceSystemServiceHideSplashScreen());

    snprintf(program, sizeof program, "/app0/openrac-%s-%s", GAME, GAME_VERSION);
    static struct run r;
    char *a[] = {program, "--data", data, "--window", "--levels", levels};
    for (unsigned i = 0; i < sizeof a / sizeof a[0]; i++) r.argv[r.argc++] = a[i];
    /* the enhanced lighting OpenRAC's launcher prepares, passed on as it does */
    snprintf(probes, sizeof probes, "%s/probes/%s", data, GAME_VERSION);
    if (exists(probes)) { r.argv[r.argc++] = "--probes"; r.argv[r.argc++] = strdup(probes); }
    /* the game on a thread with a large stack: its own functions nest deeper than the main thread allows */
    pthread_attr_t at;
    pthread_t t;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 64u << 20);
    int e = pthread_create(&t, &at, game_thread, &r);
    say("starting %s: %d", GAME "-" GAME_VERSION, e);
    if (e) { game_thread(&r); return 1; }
    pthread_join(t, NULL);
    for (;;) pause();
}
