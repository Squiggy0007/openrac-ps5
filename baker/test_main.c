/* Links the baker as a program of its own, to check that it can be. SPDX-License-Identifier: GPL-3.0-or-later */
#include <pthread.h>
#include <stdio.h>
#include "baker_call.h"
const void *vk_icdGetInstanceProcAddr(void *instance, const char *name);
const void *ps5_vk_get_instance_proc_addr(void) { return (const void *)vk_icdGetInstanceProcAddr; }
void evo_boot_log(const char *fmt, ...) { (void)fmt; }
int ps5_import_count(void); const char *ps5_import_null(int i);
static void line(void *u, const char *t) { (void)u; puts(t); }
static volatile int cancel;
int main(void)
{
    char *a[] = {"openrac-enhanced-baker", "--bake-all", "--levels-dir", "/data/openrac/active/rac1/data/port/ntsc", "--output-dir", "/data/openrac/active/rac1/data/probes/ntsc", "--jobs", "0", "--update"};
    for (int i = 0; i < ps5_import_count(); i++) if (ps5_import_null(i)) return 2;
    return openrac_baker_call(9, a, line, 0, &cancel);
}
