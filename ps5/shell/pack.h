/* Thousands of small files in one (pack.c). SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#ifdef __cplusplus
extern "C" {
#endif
#define PACK_NAME "levels.pack"
/* Every path that begins with this lives in memory. A folder renamed from there to a place on the disk becomes DEST/levels.pack. */
void pack_memory(const char *prefix);
/* DIR's levels.pack, when it has one: its files are then there for every file function of the program. 1: yes. */
int pack_mount(const char *dir);
#ifdef __cplusplus
}
#endif
