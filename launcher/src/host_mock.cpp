#include <sys/statvfs.h>
// host.h on a computer, for tests and pictures: OPENRAC_TOOLS, OPENRAC_DATA and OPENRAC_APP name the folders. With
// OPENRAC_MOCK_SLOW a step only pretends, for that many seconds; else Python really runs. SPDX-License-Identifier: GPL-3.0-or-later
#include "host.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unistd.h>

namespace {
const char* env(const char* name, const char* otherwise) { const char* v = std::getenv(name); return v ? v : otherwise; }
std::string quoted(const char* s) { std::string o = "'"; for (; *s; s++) if (*s == '\'') o += "'\\''"; else o += *s; return o + "'"; }

int pretend(const char* script, host_line line, void* user, const volatile int* cancel) {
    const double seconds = std::strtod(env("OPENRAC_MOCK_SLOW", "0"), nullptr);
    const bool levels = std::strstr(script, "extract.py"), bake = std::strstr(script, "baker");
    line(user, bake ? "Enhanced lighting | 21 levels | quality" : levels ? "Reading 21 levels" : "SCUS_971.99.iso: 11 files on the disc, boot executable SCUS_971.99");
    for (int i = 0; i <= 21; i++) {
        char t[200];
        if (bake) std::snprintf(t, sizeof t, "Lighting %.1f%% (about %d minutes left)", i * 100 / 21., 22 - i);
        else if (levels) std::snprintf(t, sizeof t, "openrac-progress: read %d/21 %d", i, i % 19);
        else std::snprintf(t, sizeof t, "  G/LEVEL%d.WAD: %d bytes", i, 10485760 + i * 4096);
        line(user, t);
        if (levels || bake) { std::snprintf(t, sizeof t, bake ? "[%d/21] level_%02d: baked in 61 s" : "level %02d: 412 meshes placed, 310 textures", i, i % 19); line(user, bake ? t : t); }
        for (int k = 0; k < 10; k++) { if (*cancel) return 130; usleep(useconds_t(seconds * 1e6 / 220)); }
    }
    if (std::getenv("OPENRAC_MOCK_FAIL")) { line(user, "error 4012: the disc's files are not those of this build (a damaged or modified image)"); return 1; }
    return 0;
}
}  // namespace

extern "C" {
const char* host_tools_root(void) { return env("OPENRAC_TOOLS", "/tmp/openrac/tools"); }
const char* host_data_root(void) { return env("OPENRAC_DATA", "/tmp/openrac/data"); }
const char* host_app_root(void) { return env("OPENRAC_APP", "/tmp/openrac/app"); }
int host_restart(void) { host_log("host_restart"); return -1; }
const char* host_app_places(void) { return env("OPENRAC_PLACES", "/tmp/openrac/places"); }
uint64_t host_free_space(const char *folder) { struct statvfs s; return statvfs(folder, &s) == 0 ? uint64_t(s.f_bavail) * s.f_frsize : 0; }
void host_log(const char* line) { std::fprintf(stderr, "%s\n", line); }

int host_run_python(const char* script, int argc, const char* const* argv, host_line line, void* user, const volatile int* cancel) {
    std::string said = std::string("python ") + script;
    for (int i = 0; i < argc; i++) said += " " + quoted(argv[i]);
    host_log(said.c_str());
    if (std::getenv("OPENRAC_MOCK_SLOW")) return pretend(script, line, user, cancel);
    std::string command = "cd " + quoted(host_tools_root()) + " && exec python3 -u " + quoted(script);
    for (int i = 0; i < argc; i++) command += " " + quoted(argv[i]);
    std::FILE* p = popen((command + " 2>&1").c_str(), "r");
    if (!p) return -1;
    char t[4096];
    while (std::fgets(t, sizeof t, p) && !*cancel) line(user, t);
    const int status = pclose(p);
    return status == -1 ? -1 : status >> 8 & 255;
}

int host_run_baker(int argc, const char* const* argv, host_line line, void* user, const volatile int* cancel) {
    if (std::getenv("OPENRAC_MOCK_NO_BAKER")) return -1;
    if (argc == 0) return 0;
    std::string said = "baker";
    for (int i = 0; i < argc; i++) said += " " + quoted(argv[i]);
    host_log(said.c_str());
    return pretend("baker", line, user, cancel);
}

int host_play(const char* id, int argc, const char* const* argv) {
    std::string said = std::string("host_play ") + id;
    for (int i = 0; i < argc; i++) said += std::string(" ") + argv[i];
    host_log(said.c_str());
    return int(0x80940005);
}
}
