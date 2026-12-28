/* How fast this console writes a large file, several ways. SPDX-License-Identifier: GPL-3.0-or-later
 * The levels are a few GB and plain writing gave 5 MB/s; which way is better can only be asked of the console. */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define SIZE ((size_t)24 << 20)
typedef void line(void *user, const char *text);
static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + (double)t.tv_nsec / 1e9; }
static unsigned char *g_bytes;
struct part { const char *path; int fd; size_t at, n, block; int bad; };
static int put(int fd, size_t at, size_t n, size_t block)
{
    for (size_t d = 0; d < n;) { const size_t k = n - d < block ? n - d : block; const ssize_t w = pwrite(fd, g_bytes + (at + d) % SIZE, k, (off_t)(at + d)); if (w <= 0) return errno ? errno : EIO; d += (size_t)w; }
    return 0;
}
static void *run_part(void *p)
{
    struct part *a = p;
    int fd = a->fd;
    if (a->path) { fd = open(a->path, O_RDWR | O_CREAT | O_TRUNC, 0666); if (fd < 0) { a->bad = errno; return NULL; } }
    a->bad = put(fd, a->path ? 0 : a->at, a->n, a->block);
    if (a->path) close(fd);
    return NULL;
}
void openrac_disk_speed(const char *folder, line *say, void *user)
{
    char p[600], q[4][640], t[300];
    snprintf(p, sizeof p, "%s/.speed-test", folder);
    if (!(g_bytes = aligned_alloc(16384, SIZE))) return;
    unsigned r = 1;
    for (size_t i = 0; i < SIZE; i += 4) { r = r * 1664525u + 1013904223u; memcpy(g_bytes + i, &r, 4); }
    static const char *const names[] = {"8 MB at once", "1 MB at once", "64 KB at once", "over a file that is there", "made long first (ftruncate)", "room asked for first (posix_fallocate)", "past the cache (O_DIRECT)", "as memory (mmap)", "4 threads, one file", "4 threads, 4 files", "read back"};
    for (int way = 0; way < 11; way++) {
        const int keeps = way == 3 || way == 10;
        int fd = open(p, O_RDWR | O_CREAT | (keeps ? 0 : O_TRUNC) | (way == 6 ? O_DIRECT : 0), 0666), bad = 0;
        const char *what = "";
        const double began = now();
        double ready = began;
        if (fd < 0) { bad = errno; what = "open"; }
        else if (way < 4) bad = put(fd, 0, SIZE, way == 1 ? 1u << 20 : way == 2 ? 1u << 16 : 8u << 20);
        else if (way == 4 || way == 5) {
            if (way == 4 ? ftruncate(fd, (off_t)SIZE) != 0 : (bad = posix_fallocate(fd, 0, (off_t)SIZE)) != 0) { if (!bad) bad = errno; what = "making room"; }
            ready = now();
            if (!bad) bad = put(fd, 0, SIZE, 8u << 20);
        } else if (way == 6) bad = put(fd, 0, SIZE, 8u << 20);
        else if (way == 7) {
            void *m = ftruncate(fd, (off_t)SIZE) == 0 ? mmap(NULL, SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0) : MAP_FAILED;
            if (m == MAP_FAILED) { bad = errno; what = "mmap"; }
            else { memcpy(m, g_bytes, SIZE); if (msync(m, SIZE, MS_SYNC) != 0) { bad = errno; what = "msync"; } munmap(m, SIZE); }
        } else if (way < 10) {
            struct part a[4];
            pthread_t th[4];
            for (int i = 0; i < 4; i++) {
                snprintf(q[i], sizeof q[i], "%s%d", p, i);
                a[i] = (struct part){way == 9 ? q[i] : NULL, fd, SIZE / 4 * (size_t)i, SIZE / 4, 1u << 20, 0};
                if (pthread_create(&th[i], NULL, run_part, &a[i]) != 0) { run_part(&a[i]); th[i] = 0; }
            }
            for (int i = 0; i < 4; i++) { if (th[i]) pthread_join(th[i], NULL); if (a[i].bad) bad = a[i].bad; if (way == 9) unlink(q[i]); }
        } else {
            unsigned char *b = aligned_alloc(16384, 1u << 20);
            for (size_t at = 0; b && at < SIZE; at += 1u << 20) if (pread(fd, b, 1u << 20, (off_t)at) <= 0) { bad = errno; break; }
            free(b);
        }
        if (fd >= 0) close(fd);
        const double s = now() - began;
        if (bad) snprintf(t, sizeof t, "  disk: %-40s no: %s error %d", names[way], what, bad);
        else snprintf(t, sizeof t, "  disk: %-40s %7.1f MB/s%s", names[way], (double)(SIZE >> 20) / (s > 1e-6 ? s : 1e-6), "");
        if (!bad && ready > began) snprintf(t + strlen(t), sizeof t - strlen(t), " (%.2f s to make room)", ready - began);
        say(user, t);
        /* the file for "over a file that is there" is the one before it */
        if (way >= 3 && way != 9) { if (way != 9 && way != 8) unlink(p); }
        if (way == 9) { fd = open(p, O_RDWR | O_CREAT | O_TRUNC, 0666); if (fd >= 0) { put(fd, 0, SIZE, 8u << 20); close(fd); } }
    }
    unlink(p);
    free(g_bytes);
    g_bytes = NULL;
}
