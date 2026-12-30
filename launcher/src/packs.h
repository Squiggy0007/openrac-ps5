// Unpacks an archive of a texture pack made for PCSX2 (.7z or .zip). SPDX-License-Identifier: GPL-3.0-or-later
// packs.cpp is RAC-RS for PS5's, brought over by tools/packs_from_racrs.py.
#pragma once
#include <functional>
#include <string>

namespace packs {
// Unpacked beside, then put in place as dir/<made>/textures. Only pictures are taken. 0 for good.
int install(const std::string& dir, const std::string& game, const std::string& archive, std::string& made,
            const std::function<void(const std::string&)>& line, const std::function<bool()>& go_on);
}  // namespace packs
