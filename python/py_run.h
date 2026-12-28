/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* Runs SCRIPT (a path below ROOT, a folder with python314.zip and OpenRAC's tools) as `python SCRIPT ARGV...` in this
 * process, on the calling thread, and returns its exit status; 130 when it was cancelled. LINE gets each line it prints
 * (from any thread, one at a time). One run at a time. */
int py_run(const char *root, const char *script, int argc, const char *const *argv, void (*line)(void *, const char *), void *user, const volatile int *cancel);
#ifdef __cplusplus
}
#endif
