/* What the launcher asks of the console (launcher/src/host.h). SPDX-License-Identifier: GPL-3.0-or-later */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "../../baker/baker_call.h"
#include "../../launcher/src/host.h"
#include "../../python/py_run.h"

int sceSystemServiceLoadExec(const char *path, char *const argv[]);

const char *host_tools_root(void) { return "/app0/tools"; }
const char *host_data_root(void) { return "/data/openrac"; }
const char *host_app_root(void) { return "/app0"; }
/* by write(): the console's stdio would keep it from the log file (main.c) */
void host_log(const char *line)
{
    char b[2048];
    int n = snprintf(b, sizeof b, "%s\n", line);
    if (n > 0) write(2, b, n < (int)sizeof b ? (size_t)n : sizeof b - 1);
}
static void say(const char *what, unsigned code) { char b[200]; snprintf(b, sizeof b, "%s 0x%08x", what, code); host_log(b); }

/* Each job on a thread of its own with a large stack: Python and the baker nest deep. */
struct job { int python; const char *script; int argc; const char *const *argv; host_line line; void *user; const volatile int *cancel; int status; };
static void *work(void *p)
{
    struct job *j = p;
    if (j->python) j->status = py_run(host_tools_root(), j->script, j->argc, j->argv, j->line, j->user, j->cancel);
    else {
        char *a[64] = {(char *)"openrac-enhanced-baker"};
        int n = 1;
        /* As OpenRAC's launcher asks for it, but for what a console needs said: how much of it to use, and where its lists are. */
        for (int i = 0; i < j->argc && n < 50; i++) {
            if (!strcmp(j->argv[i], "--jobs") && i + 1 < j->argc) { i++; continue; }
            a[n++] = (char *)j->argv[i];
        }
        static const char *const own[] = {"--jobs", "2", "--threads", "13", "--memory-mib", "4096", "--profiles-dir", "/app0/tools/port/polaris/enhanced/lighting/profiles"};
        for (unsigned i = 0; i < sizeof own / sizeof own[0]; i++) a[n++] = (char *)own[i];
        setenv("OPENRAC_LAUNCHER_VERSION", "1.2.0", 1);
        j->status = openrac_baker_call(n, a, j->line, j->user, j->cancel);
    }
    return NULL;
}
static int run(struct job *j)
{
    pthread_attr_t at;
    pthread_t t;
    pthread_attr_init(&at);
    pthread_attr_setstacksize(&at, 64u << 20);
    int e = pthread_create(&t, &at, work, j);
    pthread_attr_destroy(&at);
    if (e) return -1;
    pthread_join(t, NULL);
    return j->status;
}

int host_run_python(const char *script, int argc, const char *const *argv, host_line line, void *user, const volatile int *cancel)
{
    struct job j = {1, script, argc, argv, line, user, cancel, -1};
    return run(&j);
}

int host_run_baker(int argc, const char *const *argv, host_line line, void *user, const volatile int *cancel)
{
    if (argc == 0) return 0;
    struct job j = {0, NULL, argc, argv, line, user, cancel, -1};
    return run(&j);
}

int host_play(const char *id, int argc, const char *const *argv)
{
    char path[100], *a[64];
    int n = 0;
    snprintf(path, sizeof path, "/app0/openrac-%s.bin", id);
    if (access(path, R_OK) != 0) { say(path, 0xffffffffu); return -1; }
    for (int i = 0; i < argc && n < 63; i++) a[n++] = (char *)argv[i];
    a[n] = NULL;
    host_log(path);
    int e = sceSystemServiceLoadExec(path, a);
    say("LoadExec:", (unsigned)e);
    if (e == 0) for (int i = 0; i < 100; i++) usleep(100000);    /* the system replaces this program */
    return e ? e : -2;
}
