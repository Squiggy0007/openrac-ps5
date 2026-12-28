// The launcher's rules, said as text for tests/run.py to compare with OpenRAC's own. SPDX-License-Identifier: GPL-3.0-or-later
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "../src/host.h"
#include "../src/jobs.h"

int main(int argc, char** argv) {
    Library l({host_tools_root(), host_data_root(), host_app_root()});
    std::string error;
    if (!l.load(error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    if (argc > 2 && !std::strcmp(argv[1], "identify")) {
        for (int i = 2; i < argc; i++) {
            Image im;
            im.path = argv[i];
            std::FILE* f = std::fopen(argv[i], "rb");
            if (f) { std::fseek(f, 0, SEEK_END); im.size = std::uint64_t(std::ftell(f)); std::fclose(f); }
            identify(l.games(), im, smallest_image());
            std::printf("%s|%s\n", im.key.c_str(), im.why.c_str());
        }
        return 0;
    }
    if (argc > 1 && !std::strcmp(argv[1], "plans")) {
        for (const Game& g : l.games()) for (const Version& v : g.versions) for (const Action& a : v.actions) {
            if (a.id != "disc-files" && a.id != "port-levels" && a.id != "probe-bake" && a.id != "play") continue;
            const auto p = l.plan(v, a, "/disc.iso", error);
            std::printf("%s %s", v.key.c_str(), a.id.c_str());
            if (p) for (const std::string& s : p->args) std::printf(" %s", s.c_str());
            std::printf("%s\n", p ? "" : " -");
        }
        return 0;
    }
    // the settings file, a line at a time
    const std::string t = "# a\nx = 1\r\nenhanced_rendering=0\nx = 2\n";
    assert(ini::read_value(t, "x") == "2");
    assert(ini::read_switch(t, "enhanced_rendering") == false);
    assert(ini::with_value(t, "enhanced_rendering", "1") == "# a\nx = 1\nenhanced_rendering = 1\nx = 2\n");
    assert(ini::with_value("a = 1", "b", "2") == "a = 1\nb = 2\n");
    assert(player_folder(l.paths(), "assets/port/rac1/pal/level_00") == std::string(host_data_root()) + "/active/rac1/data/port/pal/level_00");
    assert(player_folder(l.paths(), "assets/levels/rac1").empty() && player_folder(l.paths(), "assets/levels/rac1/pal/../../x").empty() && player_folder(l.paths(), "assets/godot/rac1/pal").empty());
    assert(size_text(999'999) == "1,0 MB" && size_text(4'212'345'678) == "4,2 GB" && size_text(12) == "12 bytes");
    assert(elapsed_text(125) == "2 min 05 s" && percent_text(59.3217) == "59,32 %");
    assert(level_name("rac1", 3) == "Kerwan" && level_name("rac3", 99) == "Level 99");
    assert(title_lines("Ratchet & Clank: Going Commando").second == "Going Commando" && title_lines("Ratchet: Deadlocked").second.empty());
    std::puts("rules: good");
    return 0;
}
