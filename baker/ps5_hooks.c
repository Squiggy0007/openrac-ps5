/* What the baker asks of the system that the console answers wrongly to an app. SPDX-License-Identifier: GPL-3.0-or-later
 * Link with --wrap=sysconf. */
#include <pthread.h>
#include <stdint.h>
#include <unistd.h>

int32_t scePthreadGetaffinity(pthread_t t, uint64_t *mask);
long __real_sysconf(int name);
/* The console counts 16 processors; an app's threads run on 13 of them. */
long __wrap_sysconf(int name)
{
    if (name == _SC_NPROCESSORS_ONLN || name == _SC_NPROCESSORS_CONF) {
        static volatile long known;
        uint64_t mask = 0;
        if (!known && scePthreadGetaffinity(pthread_self(), &mask) == 0 && mask) known = __builtin_popcountll(mask);
        if (known) return known;
    }
    return __real_sysconf(name);
}

/* flock(2) keeps two bakers out of one folder. There is only this app; a refusal would stop the bake as "busy". */
int flock(int fd, int operation) { (void)fd; (void)operation; return 0; }
