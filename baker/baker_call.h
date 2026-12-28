/* OpenRAC's enhanced baker, called inside another program. SPDX-License-Identifier: GPL-3.0-or-later */
#ifndef BAKER_CALL_H
#define BAKER_CALL_H
#ifdef __cplusplus
extern "C" {
#endif
/* Runs the baker with its command line (argv[0] is ignored) on the calling thread, which wants a stack of 8 MiB or more.
 * `line` gets each line it prints, without its line end, one at a time but from any of its threads. While `*cancel` (may be
 * null) is not 0 its next line fails, which ends the bake as an error in it does: finished levels stay, and --update goes on
 * from there. Returns its exit code, 0 for success; 130 when it was cancelled. One call at a time. */
typedef void (*openrac_baker_line)(void *user, const char *text);
int openrac_baker_call(int argc, char **argv, openrac_baker_line line, void *user, const volatile int *cancel);
#ifdef __cplusplus
}
#endif
#endif
