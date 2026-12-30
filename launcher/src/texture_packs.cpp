// SPDX-License-Identifier: GPL-3.0-or-later
#include "texture_packs.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <strings.h>
#include <sys/stat.h>

#include "json.h"

namespace texture_packs {
namespace {
bool ends(const std::string& s, const char* with) { const std::size_t n = std::strlen(with); return s.size() > n && strcasecmp(s.c_str() + s.size() - n, with) == 0; }
std::string plain(const std::string& s) { std::string o; for (const char ch : s) if (std::isalnum(static_cast<unsigned char>(ch))) o += char(std::toupper(static_cast<unsigned char>(ch))); return o; }
std::string file_of(const Paths& paths, const Version& v) { return paths.data + "/settings/" + v.id() + ".texture-pack"; }
// The RAC-RS app's data folder, beside this one's: /data/rac-ps5
std::string neighbour(const Paths& paths) { return paths.data.substr(0, paths.data.rfind('/')) + "/rac-ps5"; }

// The discs a name speaks of: SCUS_971.99, scus-97199 ...
std::set<std::string> serials(const std::string& name) {
    std::set<std::string> out;
    const std::string s = plain(name);
    for (std::size_t i = 0; i + 9 <= s.size(); i++) {
        if (s[i] != 'S' || !std::strchr("CL", s[i + 1]) || !std::strchr("UEPCK", s[i + 2]) || !std::isalpha(static_cast<unsigned char>(s[i + 3]))) continue;
        if (std::all_of(s.begin() + long(i) + 4, s.begin() + long(i) + 9, [](char c) { return c >= '0' && c <= '9'; })) out.insert(s.substr(i, 9));
    }
    return out;
}
bool other_disc(const std::string& name, const Version& v) { const auto s = serials(name); return !s.empty() && !s.count(plain(v.serial)); }

// A PCSX2 name, <hashes>-<8 hex digits>: what is not one is no replacement (a readme's picture).
bool named(const std::string& stem) {
    const std::size_t at = stem.rfind('-');
    return at != std::string::npos && at && stem.size() - at == 9 && std::all_of(stem.begin() + long(at) + 1, stem.end(), [](unsigned char c) { return std::isxdigit(c); });
}
struct Seen { int pictures = 0, looked = 0, strange = 0; };
void look_at(std::FILE* f, Seen& seen) {
    unsigned char h[88] = {};
    if (std::fread(h, 1, sizeof h, f) != sizeof h) return;
    seen.looked++;
    // a named format that is not one of the three the game reads (pcsx2_dds.cpp)
    if (h[80] & 4 && std::memcmp(h + 84, "DXT1", 4) && std::memcmp(h + 84, "DXT3", 4) && std::memcmp(h + 84, "DXT5", 4)) seen.strange++;
}
// The pictures of a pack in one file (packs.cpp, ps5/shell/pack.c).
void look_in(const std::string& path, Seen& seen) {
    std::FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return;
    std::uint64_t end[2] = {};
    std::string index;
    if (fseeko(f, 0, SEEK_END) == 0) {
        const off_t size = ftello(f);
        if (size >= 24 && fseeko(f, size - 16, SEEK_SET) == 0 && std::fread(end, 1, 16, f) == 16 && end[0] <= std::uint64_t(size) - 16 && std::uint64_t(size) - 16 - end[0] < (256u << 20)) {
            index.resize(std::size_t(std::uint64_t(size) - 16 - end[0]));
            if (fseeko(f, off_t(end[0]), SEEK_SET) != 0 || std::fread(index.data(), 1, index.size(), f) != index.size()) index.clear();
        }
    }
    for (std::size_t at = 0; at + 24 <= index.size();) {
        std::uint32_t head[2];
        std::uint64_t place[2];
        std::memcpy(head, index.data() + at, 8);
        std::memcpy(place, index.data() + at + 8, 16);
        at += 24;
        if (head[1] > index.size() - at) break;
        const std::string name = index.substr(at, head[1]);
        at += head[1];
        if (head[0]) continue;
        seen.pictures++;
        if (ends(name, ".dds") && seen.looked < 40 && fseeko(f, off_t(place[0]), SEEK_SET) == 0) look_at(f, seen);
    }
    std::fclose(f);
}
void look(const std::string& dir, int depth, Seen& seen) {
    for (const std::string& name : files::list(dir)) {
        const bool dds = ends(name, ".dds");
        if (!dds && !ends(name, ".png")) { if (depth < 8 && files::is_dir(dir + "/" + name)) look(dir + "/" + name, depth + 1, seen); continue; }
        if (!named(name.substr(0, name.size() - 4))) continue;
        seen.pictures++;
        if (!dds || seen.looked >= 40) continue;
        if (std::FILE* f = std::fopen((dir + "/" + name).c_str(), "rb")) { look_at(f, seen); std::fclose(f); }
    }
}
}  // namespace

bool supported(const Version& v) { return !v.serial.empty() && v.game.compare(0, 3, "rac") == 0 && v.game != "rac5" && v.game != "rac6"; }
std::string folder(const Paths& paths) { return paths.data + "/packs"; }
std::string place(const Paths& paths, const Version& v) { return paths.data + "/pcsx2_texture_packs/" + plain(v.serial); }

std::vector<Pack> installed(const Paths& paths, const Version& v) {
    std::vector<Pack> out;
    const auto add = [&](const std::string& dir, bool ours) {
        for (const std::string& id : files::list(dir)) {
            if (id[0] == '.' || !files::is_dir(dir + "/" + id + "/textures")) continue;
            Pack p{dir + "/" + id + "/textures", id, ours};
            Json j;
            std::string error;
            if (const auto text = files::read(dir + "/" + id + "/mod.json"); text && Json::parse(*text, j, error) && !j["name"].str().empty()) p.name = j["name"].str();
            out.push_back(std::move(p));
        }
    };
    add(place(paths, v), true);
    // RAC-RS plays the American discs
    if (plain(v.serial) == "SCUS97199") add(neighbour(paths) + "/mods", false);
    if (plain(v.serial) == "SCUS97268") add(neighbour(paths) + "/rac2/mods", false);
    return out;
}

std::vector<Archive> archives(const Paths& paths, const Version& v) {
    Strings places{folder(paths), neighbour(paths) + "/packs"};
    for (int i = 0; i < 8; i++) for (const char* sub : {"", "/packs"}) places.push_back("/mnt/usb" + std::to_string(i) + sub);
    std::vector<Archive> out;
    for (const std::string& at : places) for (const std::string& name : files::list(at)) {
        struct stat s;
        const std::string path = at + "/" + name;
        if (name[0] == '.' || (!ends(name, ".7z") && !ends(name, ".zip")) || other_disc(name, v) || stat(path.c_str(), &s) != 0 || !S_ISREG(s.st_mode)) continue;
        out.push_back({path, name, std::uint64_t(s.st_size)});
    }
    return out;
}

std::string chosen(const Paths& paths, const Version& v) {
    std::string path = files::read(file_of(paths, v)).value_or("");
    path = path.substr(0, path.find('\n'));
    return !path.empty() && files::is_dir(path) ? path : "";
}

bool choose(const Paths& paths, const Version& v, const std::string& path, std::string& error) {
    if (!files::write_whole(file_of(paths, v), path + "\n", error)) return false;
    // the game's own switch for all texture packs
    const std::string settings = files::read(paths.settings(v)).value_or("");
    if (path.empty() || ini::read_switch(settings, "texture_pack").value_or(true)) return true;
    return files::write_whole(paths.settings(v), ini::with_value(settings, "texture_pack", "1"), error);
}

bool remove(const Paths& paths, const Version& v, const Pack& p, std::string& error) {
    const std::string own = place(paths, v) + "/";
    if (!p.ours || p.path.compare(0, own.size(), own) != 0 || p.path.find("/..") != std::string::npos || !ends(p.path, "/textures")) { error = "this pack is not this app's to delete"; return false; }
    if (chosen(paths, v) == p.path && !choose(paths, v, "", error)) return false;
    return files::remove_tree(p.path.substr(0, p.path.size() - std::strlen("/textures")), error);
}

std::string trouble(const std::string& path) {
    Seen seen;
    look_in(path + "/levels.pack", seen);
    look(path, 0, seen);
    if (!seen.pictures) return "There are no PCSX2 pictures in this pack.";
    if (seen.strange && seen.strange == seen.looked) return "This pack's pictures are in a format (BC7) that OpenRAC does not read yet: most of the game would keep its own textures.";
    if (seen.strange) return "Some of this pack's pictures are in a format (BC7) that OpenRAC does not read yet: those keep the game's own textures.";
    return "";
}
}  // namespace texture_packs
