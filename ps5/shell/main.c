/* OpenRAC for PS5: start-up code. SPDX-License-Identifier: GPL-3.0-or-later
 * The program's own main is linked as openrac_main. With LAUNCHER that is launcher/src/main.cpp, the app's eboot; else one of
 * OpenRAC's games, a program beside it that the launcher starts, with the arguments OpenRAC's launcher would give it.
 * The start-up order and system calls follow RUFFLE5's shell/main.c (GPL-3.0-or-later). */
#include "pack.h"
#include <dirent.h>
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
ssize_t pack_write(int fd, const void *p, size_t n);      /* pack.c */
ssize_t __wrap_write(int fd, const void *p, size_t n) { const ssize_t packed = pack_write(fd, p, n); return packed != -2 ? packed : __real_write(out_fd(fd), p, n); }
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
int main(int argc, char **argv);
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
        toast("OpenRAC crashed. Please send all the .txt files from /data/openrac");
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
    rename(DATA_DIR "/crash.txt", DATA_DIR "/before-crash.txt");
    int bad = sigaltstack(&ss, NULL) != 0;
    for (int s = 1; s < 32; s++) if (is_fault(s)) bad += __real_sigaction(s, &sa, NULL) != 0;
    say("crash report: %s", bad ? "not fully available" : "on");
}

#ifdef LAUNCHER
#define LOG_NAME "launcher.txt"
#define ERR_NAME "launcher-errors.txt"
#define NEXT "exit"
#else
#define LOG_NAME "start.txt"
#define ERR_NAME "stderr.txt"
#define NEXT "/app0/eboot.bin"      /* back to the launcher */
#endif

/* ---- the end: exit() runs the program's own handlers, then this one, and the system closes the app (going on past it can
 * crash while driver threads run) */
static void leave(int seconds)
{
    const struct timespec wait = {seconds, 100000000L}, ten = {10, 0};
    fsync(g_log);
    nanosleep(&wait, NULL);
    int e = sceSystemServiceLoadExec(NEXT, NULL);
    say("LoadExec " NEXT ": 0x%08x", (unsigned)e);
    sceSystemServiceLoadExec("exit", NULL);
    nanosleep(&ten, NULL);
}
static void at_end(void) { say("finished"); leave(1); }

void __real_exit(int code) __attribute__((noreturn));
void __wrap_exit(int code) __attribute__((noreturn));
void __wrap_exit(int code)
{
    say("exit code %d", code);
    if (code) toast("OpenRAC stopped with an error. Please send " LOG_NAME " and " ERR_NAME " from /data/openrac");
    __real_exit(code);
}

/* ---- what runs */
#ifdef LAUNCHER
#define NAME "launcher"
#else
#ifndef GAME        /* set by link.sh from the program's name, openrac-<game>-<version>, as OpenRAC names its own */
#define GAME "rac1"
#define GAME_VERSION "ntsc"
#endif
#define NAME GAME "-" GAME_VERSION
static int exists(const char *path) { struct stat s; int ok = stat(path, &s) == 0; say("%s %s", ok ? "found:  " : "missing:", path); return ok; }
#endif

struct run { int argc; char *argv[64]; };
static struct run g_run;
static void add(const char *a) { if (g_run.argc < 63) g_run.argv[g_run.argc++] = strdup(a); }

static void *program_thread(void *p)
{
    (void)p;
#ifndef LAUNCHER
    pthread_set_name_np(pthread_self(), "ee");
#endif
    ps5_fp_ieee();
    int rc = openrac_main(g_run.argc, g_run.argv);
    say("the program ended with %d", rc);
    exit(rc);
}

#ifdef LAUNCHER
/* once: how fast this console writes, each way there is (disk_speed.c), into disk-speed.txt */
void openrac_disk_speed(const char *folder, void (*line)(void *, const char *), void *user);
static void speed_line(void *f, const char *t) { fprintf(f, "%s\n", t); fflush(f); }
static void *speed_thread(void *p)
{
    (void)p;
    sleep(5);       /* after the launcher's own start */
    FILE *f = fopen(DATA_DIR "/disk-speed.new", "w");
    if (!f) return NULL;
    fprintf(f, "build %s\n", PORT_BUILD);
    openrac_disk_speed(DATA_DIR, speed_line, f);
    fclose(f);
    rename(DATA_DIR "/disk-speed.new", DATA_DIR "/disk-speed.txt");
    return NULL;
}
#endif

int main(int argc, char **argv)
{
    ps5_fp_ieee();
    umask(0);       /* what the app makes can be deleted by the player's file tools, which run as someone else */
    mkdir(DATA_DIR, 0777);
    /* the logs of the time before stay, as before-... */
    rename(DATA_DIR "/" LOG_NAME, DATA_DIR "/before-" LOG_NAME);
    rename(DATA_DIR "/" ERR_NAME, DATA_DIR "/before-" ERR_NAME);
    g_log = open(DATA_DIR "/" LOG_NAME, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    g_errfd = open(DATA_DIR "/" ERR_NAME, O_WRONLY | O_CREAT | O_TRUNC, 0666);
    setvbuf(stderr, NULL, _IONBF, 0);
    say("OpenRAC for PS5, build " PORT_BUILD ", " NAME);
    crash_setup();
    for (int i = 0; i < argc && argv && argv[i]; i++) say("argument %d: %s", i, argv[i]);
    int missing = 0;
    for (int i = 0; i < ps5_import_count(); i++) {
        const char *n = ps5_import_null(i);
        if (n) { missing++; say("missing on this console: %s", n); }
    }
    say("%d system functions checked, %d missing", ps5_import_count(), missing);
    say("graphics init = 0x%08x", (unsigned)sceAgcInit(8));
    /* OpenRAC keeps saves, settings and controls in <XDG_DATA_HOME>/openrac */
    setenv("XDG_DATA_HOME", "/data", 1);
    setenv("HOME", DATA_DIR, 1);
    setenv("TMPDIR", DATA_DIR "/tmp", 1);
    mkdir(DATA_DIR "/tmp", 0777);
    atexit(at_end);
#ifdef LAUNCHER
    /* folders that builds up to 10 made closed to others */
    static const char *const games[] = {"rac1", "rac2", "rac3", "rac4", "rac5", "rac6"}, *const made[] = {"", "/data", "/data/crashes", "/data/iso_data", "/data/port", "/data/probes"};
    for (unsigned g = 0; g < sizeof games / sizeof games[0]; g++) for (unsigned m = 0; m < sizeof made / sizeof made[0]; m++) {
        char d[200];
        snprintf(d, sizeof d, DATA_DIR "/active/%s%s", games[g], made[m]);
        chmod(d, 0777);
    }
    static const char *const own[] = {"", "/active", "/iso", "/memcard", "/settings", "/controls", "/launcher", "/screenshots", "/tmp"};
    for (unsigned i = 0; i < sizeof own / sizeof own[0]; i++) { char d[200]; snprintf(d, sizeof d, DATA_DIR "%s", own[i]); chmod(d, 0777); }
    add("/app0/openrac-launcher");
#else
    /* the texture pack made for PCSX2 that the launcher has on: the variables of one program do not reach the next */
    {
        static char pack[1024];
        const int f = open(DATA_DIR "/settings/" NAME ".texture-pack", O_RDONLY);
        const ssize_t n = f >= 0 ? read(f, pack, sizeof pack - 1) : 0;
        if (f >= 0) close(f);
        pack[n > 0 ? n : 0] = 0;
        pack[strcspn(pack, "\r\n")] = 0;
        struct stat s;
        if (pack[0] && stat(pack, &s) == 0 && S_ISDIR(s.st_mode)) { char in[1100]; snprintf(in, sizeof in, "%s/textures", pack);
            const int one = pack_mount(pack) | pack_mount(in);      /* its pictures in one file, as the launcher writes them */
            setenv("OPENRAC_PCSX2_TEXTURE_PACK", pack, 1); say("texture pack: %s%s", pack, one ? " (in one file)" : ""); }
        else if (pack[0]) say("texture pack: %s is not there", pack);
    }
    add("/app0/openrac-" NAME);
    int given = 0;
    while (given < argc && argv && argv[given] && strcmp(argv[given], "--data")) given++;
    if (given < argc && argv && argv[given]) for (int i = given; i < argc && argv[i]; i++) add(argv[i]);    /* the launcher's */
    else {
        const char *const data = DATA_DIR "/active/" GAME "/data", *const levels = DATA_DIR "/active/" GAME "/data/port/" GAME_VERSION, *const probes = DATA_DIR "/active/" GAME "/data/probes/" GAME_VERSION;
        if (exists(DATA_DIR "/active/" GAME "/data/iso_data/" GAME "/sectors.tsv") + exists(levels) < 2) {
            toast("This game is not set up yet: install it from your disc in the launcher");
            sceSystemServiceHideSplashScreen();
            leave(5);
        }
        add("--data"); add(data); add("--window"); add("--levels"); add(levels);
        if (exists(probes)) { add("--probes"); add(probes); }
    }
#endif
#ifdef LAUNCHER
    for (unsigned g = 0; g < sizeof games / sizeof games[0]; g++) {
        char d[200], v[500];
        snprintf(d, sizeof d, DATA_DIR "/active/%s/data/iso_data/%s", games[g], games[g]);
        if (pack_mount(d)) say("disc image read where it is: %s", games[g]);
        snprintf(d, sizeof d, DATA_DIR "/active/%s/data/port", games[g]);
        DIR *l = opendir(d);
        for (struct dirent *e; l && (e = readdir(l));) if (e->d_name[0] != '.') { snprintf(v, sizeof v, "%s/%s", d, e->d_name); if (pack_mount(v)) say("levels in one file: %s", v); }
        if (l) closedir(l);
    }
#else
    for (int i = 0; i + 1 < g_run.argc; i++) {
        char d[600];
        snprintf(d, sizeof d, "%s/iso_data/" GAME, g_run.argv[i + 1]);
        if (!strcmp(g_run.argv[i], "--levels") && pack_mount(g_run.argv[i + 1])) say("levels in one file");
        if (!strcmp(g_run.argv[i], "--data") && pack_mount(d)) say("disc image read where it is");
    }
#endif
#ifdef LAUNCHER
    if (access(DATA_DIR "/disk-speed.txt", F_OK) != 0) { pthread_t st; if (pthread_create(&st, NULL, speed_thread, NULL) == 0) pthread_detach(st); }
#endif
    ps5_speed_start();
    say("hide splash = 0x%08x", (unsigned)sceSystemServiceHideSplashScreen());
    /* on a thread with a large stack: the programs' functions nest deeper than the main thread allows */
    pthread_attr_t at;
    pthread_t t;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 64u << 20);
    int e = pthread_create(&t, &at, program_thread, NULL);
    say("starting " NAME ": %d", e);
    if (e) program_thread(NULL);
    pthread_join(t, NULL);
    for (;;) pause();
}
