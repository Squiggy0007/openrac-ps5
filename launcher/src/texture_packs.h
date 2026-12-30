// Texture packs made for PCSX2, which OpenRAC reads as they are (docs/port/TEXTURE_PACKS.md, "PCSX2 packs"): one at a time,
// from the folder it is told of. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <string>
#include <vector>

#include "library.h"

namespace texture_packs {
struct Pack { std::string path, name; bool ours = false; };  // path: the folder with the pictures; ours: this app unpacked it
struct Archive { std::string path, name; std::uint64_t size = 0; };

bool supported(const Version& v);
std::string folder(const Paths& paths);                              // where the player puts archives
std::string place(const Paths& paths, const Version& v);             // where this app unpacks them
// The packs of this disc: this app's, and those the RAC-RS app has unpacked, used where they are.
std::vector<Pack> installed(const Paths& paths, const Version& v);
std::vector<Archive> archives(const Paths& paths, const Version& v);  // not those whose name says another disc
// The one that is on; empty: none. The game's own start (ps5/shell/main.c) reads the same file.
std::string chosen(const Paths& paths, const Version& v);
bool choose(const Paths& paths, const Version& v, const std::string& path, std::string& error);  // "": none
bool remove(const Paths& paths, const Version& v, const Pack& p, std::string& error);            // only this app's
std::string trouble(const std::string& path);  // why OpenRAC could use none of it, or little; empty: nothing found
}  // namespace texture_packs
