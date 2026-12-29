// SPDX-License-Identifier: GPL-3.0-or-later
#include "library.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <sys/stat.h>

#include "digest.h"

namespace {

bool starts(std::string_view s, std::string_view with) { return s.substr(0, with.size()) == with; }
bool ends(std::string_view s, std::string_view with) { return s.size() >= with.size() && s.substr(s.size() - with.size()) == with; }

Strings split(const std::string& s, char by) {
    Strings out;
    for (std::size_t from = 0;;) {
        const std::size_t at = s.find(by, from);
        out.push_back(s.substr(from, at - from));
        if (at == std::string::npos) return out;
        from = at + 1;
    }
}

bool plain_name(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-'; });
}

std::string trim(const std::string& s) {
    const std::size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

Strings strings(const Json& list) {
    Strings out;
    for (const Json& i : list.items) out.push_back(i.str());
    return out;
}

bool read_json(const std::string& path, Json& out, std::string& error) {
    const auto text = files::read(path);
    if (!text) { error = "cannot read " + path; return false; }
    if (Json::parse(*text, out, error)) return true;
    error = path + ": " + error;
    return false;
}

// Steps a version that is not ready has none of (actions.rs, PORT_STEPS).
constexpr const char* kPortSteps[] = {"disc-files", "port-build", "port-rebuild", "port-part", "probe-bake", "interface-export", "interface-run", "play-edited"};

}  // namespace

const Action* Version::action(std::string_view id) const {
    for (const Action& a : actions) if (a.id == id) return &a;
    return nullptr;
}

Strings unlocked(const Paths& paths) {
    return split(ini::read_value(files::read(paths.data + "/launcher/launcher.ini").value_or(""), "games_unlocked").value_or(""), ',');
}

bool Library::load(std::string& error) {
    m_games.clear();
    Json actions, progress;
    if (!read_json(m_paths.tools + "/launcher/actions.json", actions, error)) return false;
    if (actions["format"].number != 1) { error = "launcher/actions.json is newer than this launcher reads"; return false; }
    std::string ignored;
    const Strings found = unlocked(m_paths);
    read_json(m_paths.tools + "/progress/summary.json", progress, ignored);

    for (const std::string& id : files::list(m_paths.tools + "/games")) {
        const std::string path = m_paths.tools + "/games/" + id + "/game.json";
        if (!files::exists(path)) continue;
        Json raw;
        if (!read_json(path, raw, error)) return false;
        Game game;
        game.id = raw["id"].str(id);
        game.title = shown_title(raw["title"].str(id));
        game.short_name = raw["short"].str(id);
        game.year = int(raw["year"].number);
        for (const auto& [name, v] : raw["versions"].members) {
            Version out;
            out.game = game.id;
            out.name = name;
            out.key = game.id + "/" + name;
            out.region = v["region"].str();
            out.serial = v["serial"].str();
            out.disc_size = std::uint64_t(v["disc"]["size"].number);
            out.boot_size = std::uint64_t(v["boot"]["size"].number);
            out.boot_sha1 = v["boot"]["sha1"].str();
            out.boot_sha256 = v["boot"]["sha256"].str();
            const Json& percent = progress[out.key]["progress"]["percent"];
            if (percent) out.percent = percent.number;
            const std::string unready = raw["unready"].str(v["unready"].str());
            out.locked = raw["locked"].is(true) && std::find(found.begin(), found.end(), game.id) == found.end();
            for (const Json& a : actions["versions"][out.key].items) {
                Action act;
                act.id = a["id"].str();
                if (!unready.empty() && std::any_of(std::begin(kPortSteps), std::end(kPortSteps), [&](const char* s) { return act.id == s; })) continue;
                act.label = a["label"].str();
                act.description = a["description"].str();
                act.kind = a["kind"].str();
                act.state = a["state"].str("planned");
                act.program = a["program"].str();
                act.artifact = a["artifact"].str();
                act.makes = a["makes"].str();
                act.warning = a["warning"].str();
                act.args = strings(a["args"]);
                for (const Json& n : a["needs"].items) act.needs.push_back({n["path"].str(), n["from"].str()});
                if ((!unready.empty() || out.locked) && act.kind == "play") { act.state = "planned"; act.warning.clear(); }
                out.actions.push_back(std::move(act));
            }
            game.versions.push_back(std::move(out));
        }
        if (!game.versions.empty()) m_games.push_back(std::move(game));
    }
    if (m_games.empty()) { error = "no games in " + m_paths.tools + "/games"; return false; }
    return true;
}

const Version* Library::version(const std::string& key) const {
    for (const Game& g : m_games) for (const Version& v : g.versions) if (v.key == key) return &v;
    return nullptr;
}

Installed Library::installed(const std::string& game) const {
    Installed out;
    const std::string dir = m_paths.game_data(game) + "/iso_data/" + game;
    Json info;
    std::string error;
    if (!read_json(dir + "/buildinfo.json", info, error) || info.items.empty()) return out;
    if (!files::exists(dir + "/disc.iso") && !files::exists(dir + "/sectors.tsv")) return out;
    out.there = true;
    // The player's image, which the game reads where it is (disc.link, ps5/shell/pack.c).
    if (const auto link = files::read(dir + "/disc.link")) {
        out.reads = link->substr(0, link->find('\n'));
        out.reads_there = files::exists(out.reads);
    }
    out.version = info.items[0]["version"].str();
    out.image = info.items[0]["image"].str();
    return out;
}

const Image* Library::image_of(const std::string& key, const std::vector<Image>& images) const {
    for (const Image& i : images) if (i.key == key && !i.part) return &i;
    return nullptr;
}

const Version& Library::chosen(const Game& game, const std::vector<Image>& images) const {
    const Installed own = installed(game.id);
    if (own.there) for (const Version& v : game.versions) if (v.key == own.version) return v;
    // Of the player's images one with a program here comes first.
    for (const Version& v : game.versions) if (image_of(v.key, images) && has_program(v)) return v;
    for (const Version& v : game.versions) if (image_of(v.key, images)) return v;
    for (const Version& v : game.versions) if (has_program(v)) return v;
    return game.versions.front();
}

std::string Library::disc_of(const Version& v, const std::vector<Image>& images) const {
    if (const Image* i = image_of(v.key, images)) return i->path;
    const std::string kept = m_paths.game_data(v.game) + "/iso_data/" + v.game + "/disc.iso";
    return installed(v.game).version == v.key && files::exists(kept) ? kept : "";
}

bool Library::has_program(const Version& v) const { return files::exists(m_paths.app + "/openrac-" + v.id() + ".bin"); }

std::string player_folder(const Paths& paths, const std::string& relative) {
    std::string rel = relative;
    while (!rel.empty() && rel.back() == '/') rel.pop_back();
    const Strings p = split(rel, '/');
    if (p.size() < 4 || p[0] != "assets" || (p[1] != "levels" && p[1] != "packed" && p[1] != "port") || !plain_name(p[2]) || !plain_name(p[3])) return "";
    std::string out = paths.game_data(p[2]) + "/" + p[1] + "/" + p[3];
    for (std::size_t i = 4; i < p.size(); i++) {
        if (p[i].empty() || p[i] == "." || p[i] == "..") return "";
        out += "/" + p[i];
    }
    return out;
}

std::string Library::absolute(const std::string& path) const {
    std::string rel = path;
    if (starts(rel, m_paths.tools + "/")) rel = rel.substr(m_paths.tools.size() + 1);
    else if (starts(rel, "/")) return path;
    const std::string mine = player_folder(m_paths, rel);
    return mine.empty() ? m_paths.tools + "/" + rel : mine;
}

std::optional<std::string> Library::fill(const std::string& text, const Version& v, const std::string& disc, std::string& error) const {
    std::string out;
    for (std::size_t at = 0; at < text.size();) {
        const std::size_t close = text[at] == '{' ? text.find('}', at) : std::string::npos;
        const std::string name = close == std::string::npos ? "" : text.substr(at + 1, close - at - 1);
        if (name.empty() || !std::all_of(name.begin(), name.end(), [](unsigned char c) { return std::islower(c) || c == '_'; })) { out += text[at++]; continue; }
        at = close + 1;
        if (name == "root") out += m_paths.tools;
        else if (name == "data") out += m_paths.game_data(v.game);
        else if (name == "disc") {
            if (disc.empty()) { error = "the disc image was not found"; return std::nullopt; }
            out += disc;
        } else if (name == "serial") out += v.serial;
        else if (name == "key") out += v.key;
        else if (name == "python" || name == "artifact") out += "{" + name + "}";
        else { error = "unknown placeholder {" + name + "}"; return std::nullopt; }
    }
    return out;
}

bool Library::done(const Version& v, const Action& a) const {
    const std::string& what = a.makes.empty() ? a.artifact : a.makes;
    std::string error;
    const auto filled = fill(what, v, "", error);
    return !what.empty() && filled && files::exists(absolute(*filled));
}

std::string Library::missing(const Version& v, const Action& a) const {
    // The check of the levels is run by the game's own program, which the launcher cannot start and come back from: what
    // it leaves is not waited for, the levels it checks are.
    const Action* check = v.action("port-levels-check");
    const Action* levels = v.action("port-levels");
    std::string error;
    for (const Need& n : a.needs) {
        const auto path = fill(n.path, v, "", error);
        if (!path) return n.from;
        if (files::exists(absolute(*path))) continue;
        if (check && !check->makes.empty()) {
            const auto made = fill(check->makes, v, "", error);
            if (made && absolute(*made) == absolute(*path) && levels && done(v, *levels)) continue;
        }
        return n.from;
    }
    return "";
}

std::optional<Plan> Library::plan(const Version& v, const Action& a, const std::string& disc, std::string& error) const {
    Plan out;
    if (a.state == "planned") { error = a.label + ": not connected to the launcher yet"; return std::nullopt; }
    out.program = a.program;
    bool elsewhere = false;
    for (const std::string& arg : a.args) {
        auto filled = fill(arg, v, disc, error);
        if (!filled) return std::nullopt;
        std::string rel = starts(*filled, m_paths.tools + "/") ? filled->substr(m_paths.tools.size() + 1) : *filled;
        if (const std::string mine = player_folder(m_paths, rel); !mine.empty()) { filled = mine; elsewhere = true; }
        out.args.push_back(*filled);
    }
    // As the copy an installer carries says it (tools/bundle_standalone.py): the levels go outside OpenRAC's own folder.
    if (elsewhere && a.id == "port-levels" && std::find(out.args.begin(), out.args.end(), "--anywhere") == out.args.end()) out.args.push_back("--anywhere");
    return out;
}

bool Library::read_from(const Version& v, const std::string& image, std::string& error) const {
    const std::string link = m_paths.game_data(v.game) + "/iso_data/" + v.game + "/disc.link", old = files::read(link).value_or("");
    const std::size_t line = old.find('\n');
    return files::write_whole(link, image + (line == std::string::npos ? "\n" : old.substr(line)), error);
}

Plan Library::plan_extract(const Version& v, const std::string& disc) const {
    return {"{python}", {"tools/extractor.py", disc, "--game", v.game, "--extract", "--validate", "--proj-path", m_paths.game_data(v.game)}};
}

Strings Library::play_args(const Version& v, std::string& error) const {
    const Action* play = v.action("play");
    if (!play) { error = "this game has no Play"; return {}; }
    auto p = plan(v, *play, "", error);
    if (!p) return {};
    Strings out = p->args;
    out.push_back("--no-mods");  // the Mods switch is off, as it is at first in OpenRAC's launcher
    if (enhanced::supported(v) && enhanced::on(files::read(m_paths.settings(v)).value_or(""))) {
        out.push_back("--probes");
        out.push_back(m_paths.game_data(v.game) + "/probes/" + v.name);
    }
    return out;
}

bool Library::uninstall(const Version& v, std::string& error) const {
    const std::string dir = m_paths.game_data(v.game);
    for (const char* sub : {"iso_data", "decompiler_out", "out"})
        for (const std::string& name : files::list(dir + "/" + sub))
            if (name == v.game || starts(name, v.game + "@") || name == "_temp") if (!files::remove_tree(dir + "/" + sub + "/" + name, error)) return false;
    // The levels and the lighting made from the disc go with it: they are read again by the next set-up.
    return files::remove_tree(dir + "/port", error) && files::remove_tree(dir + "/probes", error);
}

// ---- images

namespace {

constexpr std::uint32_t kSector = 2048;

struct Iso {
    std::FILE* f;
    bool read(std::uint64_t at, void* out, std::size_t n) const { return fseeko(f, off_t(at), SEEK_SET) == 0 && std::fread(out, 1, n, f) == n; }
    static std::uint32_t u32(const std::uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | std::uint32_t(p[3]) << 24; }
    // The root directory; false when there is no volume descriptor.
    bool root(std::uint32_t& lba, std::uint32_t& size) const {
        std::uint8_t pvd[kSector];
        if (!read(16 * kSector, pvd, kSector) || std::memcmp(pvd + 1, "CD001", 5) != 0) return false;
        lba = u32(pvd + 156 + 2);
        size = u32(pvd + 156 + 10);
        return true;
    }
    // A file of the root directory by its name, any case, without its version.
    bool find(const std::string& want, std::uint32_t& lba, std::uint32_t& size) const {
        std::uint32_t at = 0, bytes = 0;
        if (!root(at, bytes) || bytes > 64 * kSector) return false;
        std::vector<std::uint8_t> d(bytes);
        if (!read(std::uint64_t(at) * kSector, d.data(), bytes)) return false;
        auto upper = [](std::string s) { for (char& c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; };
        for (std::size_t i = 0; i < d.size();) {
            const std::size_t len = d[i];
            if (len == 0) { i = (i / kSector + 1) * kSector; continue; }
            if (len < 33 || i + len > d.size() || 33u + d[i + 32] > len) return false;
            std::string name(reinterpret_cast<const char*>(&d[i + 33]), d[i + 32]);
            name = name.substr(0, name.find(';'));
            if (upper(name) == upper(want)) { lba = u32(&d[i + 2]); size = u32(&d[i + 10]); return true; }
            i += len;
        }
        return false;
    }
};

}  // namespace

void identify(const std::vector<Game>& games, Image& image, std::uint64_t smallest) {
    image.key.clear();
    image.why.clear();
    image.part = false;
    if (image.size < smallest) { image.why = "the image is too small to be a PlayStation 2 disc"; return; }
    std::FILE* f = std::fopen(image.path.c_str(), "rb");
    if (!f) { image.why = "the image cannot be read"; return; }
    const Iso iso{f};
    std::uint32_t lba = 0, size = 0;
    std::string serial;
    if (!iso.root(lba, size)) image.why = "the image is not an ISO 9660 disc image";
    else if (iso.find("SYSTEM.CNF", lba, size) && size < 65536) {
        std::string text(size, 0);
        if (iso.read(std::uint64_t(lba) * kSector, text.data(), size))
            for (const std::string& line : split(text, '\n')) {
                const std::size_t eq = line.find('=');
                if (eq == std::string::npos || trim(line.substr(0, eq)) != "BOOT2") continue;
                std::string value = trim(line.substr(eq + 1));
                value = value.substr(value.rfind('\\') == std::string::npos ? 0 : value.rfind('\\') + 1);
                serial = value.substr(0, value.find(';'));
                break;
            }
    }
    if (image.why.empty() && (serial.empty() || !iso.find(serial, lba, size)))
        image.why = "the image has no boot executable (no SYSTEM.CNF, or the file it names is missing)";
    if (image.why.empty()) {
        std::vector<const Version*> known;
        for (const Game& g : games) for (const Version& v : g.versions) if (v.serial == serial) known.push_back(&v);
        if (known.empty()) image.why = "the image is not a version of this game that OpenRAC knows (" + serial + ")";
        else {
            Digest one(false), two(true);
            std::vector<char> b(1 << 20);
            bool ok = fseeko(f, off_t(std::uint64_t(lba) * kSector), SEEK_SET) == 0;
            for (std::uint64_t left = size; ok && left;) {
                const std::size_t n = std::fread(b.data(), 1, std::size_t(std::min<std::uint64_t>(left, b.size())), f);
                if (!n) ok = false;
                one.add(b.data(), n);
                two.add(b.data(), n);
                left -= n;
            }
            const std::string sha1 = one.hex(), sha256 = two.hex();
            for (const Version* v : known)  // by SHA-1, else (a build pinned by its SHA-256 alone) by that
                if (ok && (v->boot_sha1.empty() ? v->boot_sha256 == sha256 : v->boot_sha1 == sha1)) { image.key = v->key; image.part = image.size < v->disc_size; break; }
            if (image.key.empty())
                image.why = ok ? "the boot executable is not the build OpenRAC knows for this serial (a different revision, or a damaged image) (" + serial + ")"
                               : serial + " runs past the end of the image";
        }
    }
    std::fclose(f);
}

// ---- names

std::string shown_title(const std::string& title) { return title == "Ratchet & Clank: Secret Agent Clank" ? "Secret Agent Clank" : title; }

std::string short_title(const std::string& title) {
    for (const char* series : {"Ratchet & Clank: ", "Ratchet: "}) if (starts(title, series)) return title.substr(std::strlen(series));
    return title;
}

std::pair<std::string, std::string> title_lines(const std::string& title) {
    constexpr std::string_view series = "Ratchet & Clank: ";
    if (!starts(title, series)) return {title, ""};
    return {"Ratchet & Clank:", title.substr(series.size())};
}

std::string region_label(const std::string& v) {
    static const std::map<std::string, std::string> names = {{"pal", "PAL"}, {"pal1", "PAL v1.00"}, {"ntsc", "NTSC-U"}, {"ntsc2", "NTSC-U v2.00"}, {"jp", "NTSC-J"}};
    if (const auto it = names.find(v); it != names.end()) return it->second;
    std::string out = v;
    for (char& c : out) c = char(std::toupper(static_cast<unsigned char>(c)));
    return out;
}

std::string size_text(std::uint64_t bytes) {
    static const char* units[] = {"bytes", "KB", "MB", "GB", "TB"};
    double value = double(bytes);
    int unit = 0;
    while (value >= 1000 && unit < 4) { value /= 1000; unit++; }
    value = unit == 0 ? std::round(value) : std::round(value * 10) / 10;
    if (value >= 1000 && unit < 4) { value /= 1000; unit++; }
    char t[40];
    std::snprintf(t, sizeof t, unit && value < 10 ? "%.1f" : "%.0f", value);

    return std::string(t) + " " + units[unit];
}

std::string percent_text(double p) {
    char t[40];
    std::snprintf(t, sizeof t, "%.2f", p);
    std::string s = t;      // 100%, 95.6%, 12.56%
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s + "%";
}

std::string elapsed_text(double seconds) {
    const int s = std::max(0, int(std::lround(seconds))), m = s / 60;
    char t[40];
    if (s < 60) std::snprintf(t, sizeof t, "%d s", s);
    else if (m < 60) std::snprintf(t, sizeof t, "%d min %02d s", m, s % 60);
    else std::snprintf(t, sizeof t, "%d h %02d min", m / 60, m % 60);
    return t;
}

// ---- settings file

namespace ini {
namespace {
template <class F> void lines(const std::string& text, F f) {
    for (std::size_t from = 0; from < text.size();) {
        std::size_t to = text.find('\n', from);
        if (to == std::string::npos) to = text.size();
        std::string line = text.substr(from, to - from);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        f(line);
        from = to + 1;
    }
}
bool names(const std::string& line, const std::string& key, std::string* value) {
    const std::string t = trim(line);
    const std::size_t eq = t.find('=');
    if (t.empty() || t[0] == '#' || eq == std::string::npos || trim(t.substr(0, eq)) != key) return false;
    if (value) *value = trim(t.substr(eq + 1));
    return true;
}
}  // namespace

std::optional<std::string> read_value(const std::string& text, const std::string& key) {
    std::optional<std::string> found;
    lines(text, [&](const std::string& l) { std::string v; if (names(l, key, &v)) found = v; });
    return found;
}

std::optional<bool> read_switch(const std::string& text, const std::string& key) {
    const auto v = read_value(text, key);
    if (!v) return std::nullopt;
    for (const char* on : {"1", "true", "on", "yes"}) if (*v == on) return true;
    for (const char* off : {"0", "false", "off", "no"}) if (*v == off) return false;
    return std::nullopt;
}

std::string with_value(const std::string& text, const std::string& key, const std::string& value) {
    const std::string line = key + " = " + value;
    std::string out;
    bool done = false;
    lines(text, [&](const std::string& l) {
        const bool it = names(l, key, nullptr);
        out += (it ? line : l) + "\n";
        done |= it;
    });
    return done ? out : out + line + "\n";
}
}  // namespace ini

// ---- Enhanced graphics

namespace enhanced {

bool supported(const Version& v) {
    if (v.game == "rac1") return v.name == "pal" || v.name == "ntsc";
    if (v.game == "rac2") return v.name == "ntsc" || v.name == "pal" || v.name == "ntsc2";
    return (v.game == "rac3" || v.game == "rac4") && (v.name == "pal" || v.name == "ntsc");
}

const std::vector<Setting>& settings() {
    static const std::vector<Setting> all = {
        {"shadow_quality", "Shadow quality", "choice", "Low uses the smallest shadow textures. Medium balances detail and cost. High keeps the sharpest shadows.", "high",
         {{"off", "Off"}, {"low", "Low"}, {"medium", "Medium"}, {"high", "High"}}},
        {"shadow_filter", "Shadow filtering", "choice", "Soft blurs shadow edges with a wide filter. Fast costs less and leaves them harder.", "soft", {{"fast", "Fast"}, {"soft", "Soft"}}},
        {"gtao", "Ambient occlusion", "bool", "Soft shade in corners and under objects.", "1", {}},
        {"gtao_quality", "Occlusion quality", "choice", "", "performance", {{"low", "Low"}, {"performance", "Performance"}, {"quality", "Quality"}}},
        {"texture_filter", "Texture upscaling", "choice", "Enlarges world textures while keeping edges sharp.", "edge-aware", {{"normal", "Normal"}, {"edge-aware", "Edge-aware (2x)"}}},
        {"temporal_quality", "Temporal upscaling", "choice", "Reconstructs a lower-resolution world image (AMD FSR 3.1). The HUD stays at full resolution.", "quality",
         {{"off", "Off"}, {"native-aa", "Native AA"}, {"quality", "Quality"}, {"balanced", "Balanced"}, {"performance", "Performance"}}},
        {"effects_detail", "Effects detail", "choice", "Controls water geometry, foliage and blended lighting, and far shadow updates.", "high", {{"low", "Low"}, {"medium", "Medium"}, {"high", "High"}}},
        {"early_lighting_quality", "Early Lit cache quality", "choice", "Normal stores one lighting sample per 4x4 pixels. High stores one per 2x2 pixels.", "normal", {{"normal", "Normal"}, {"high", "High"}}},
        {"agx_preview", "Color Correction", "bool", "Balances colour and contrast for a softer, more natural image, and lets you adjust brightness.", "1", {}},
        {"agx_brightness", "Brightness", "float", "Makes the image darker or brighter.", "0.5", {}, 0, 1, 0.01},
        {"motion_blur", "Motion blur", "bool", "Subtle motion blur to enhance animations. Takes about 3 ms of a frame at 4K, so it can cost frames.", "0", {}},
        {"motion_blur_quality", "Motion blur quality", "choice", "Quality finds blur trails at full resolution. Performance costs less with nearly the same trails.", "performance",
         {{"performance", "Performance"}, {"quality", "Quality"}}},
        {"temporal_sharpness", "Upscaling sharpening", "float", "", "0.2", {}, 0, 1, 0.05, true},
    };
    return all;
}

std::string read(const std::string& text, const Setting& s) {
    if (s.key == "shadow_quality" && ini::read_switch(text, "enhanced_shadows") == false) return "off";
    if (s.kind == "bool") {
        const auto v = ini::read_switch(text, s.key);
        return v ? (*v ? "1" : "0") : s.normal;
    }
    const auto v = ini::read_value(text, s.key);
    if (!v) return s.normal;
    if (s.kind == "choice") return std::any_of(s.choices.begin(), s.choices.end(), [&](const Choice& c) { return c.value == *v; }) ? *v : s.normal;
    char* end = nullptr;
    const double x = std::strtod(v->c_str(), &end);
    return end != v->c_str() && !*end && x >= s.min && x <= s.max ? *v : s.normal;
}

bool on(const std::string& text) { return ini::read_switch(text, "enhanced_rendering").value_or(false); }

bool set(const Paths& paths, const Version& v, const std::string& key, const std::string& value, std::string& error) {
    std::string text = files::read(paths.settings(v)).value_or("");
    if (key == "shadow_quality") {  // the port keeps a switch and a quality
        text = ini::with_value(text, "enhanced_shadows", value == "off" ? "0" : "1");
        if (value != "off") text = ini::with_value(text, key, value);
    } else text = ini::with_value(text, key, value);
    return files::write_whole(paths.settings(v), text, error);
}

bool set_enabled(const Paths& paths, const Version& v, bool on, const char* preset, std::string& error) {
    // enhanced.rs, PRESETS (port/game/common/settings.cpp, kPresets)
    static const char* const keys[15] = {"render_scale", "temporal_quality", "enhanced_shadows", "shadow_quality", "shadow_filter", "gtao_quality", "motion_blur", "texture_filter",
                                         "effects_detail", "bounced_light", "reflection_probes", "agx_preview", "gtao", "modern_water", "early_lighting_quality"};
    static const char* const classic[15] = {"100", "off", "1", "medium", "soft", "low", "0", "normal", "low", "0", "0", "0", "1", "0", "normal"};
    static const char* const balanced[15] = {"100", "balanced", "1", "medium", "soft", "performance", "1", "edge-aware", "medium", "1", "0", "1", "1", "1", "normal"};
    std::string text = ini::with_value(files::read(paths.settings(v)).value_or(""), "enhanced_rendering", on ? "1" : "0");
    if (preset) for (int i = 0; i < 15; i++) if (std::strcmp(keys[i], "motion_blur") != 0 && std::strcmp(keys[i], "render_scale") != 0) text = ini::with_value(text, keys[i], (std::strcmp(preset, "classic") == 0 ? classic : balanced)[i]);
    return files::write_whole(paths.settings(v), text, error);
}

namespace {

// A file's digest, kept while its size and change time stay the same (bakes.rs, sha256). Empty without the file.
std::string digest_of(const std::string& path) {
    struct Known { std::int64_t size, changed; std::string digest; };
    static std::map<std::string, Known> known;
    static std::mutex lock;
    struct stat s;
    if (stat(path.c_str(), &s) != 0) return "";
    const std::scoped_lock hold(lock);
    Known& k = known[path];
    if (k.digest.empty() || k.size != s.st_size || k.changed != s.st_mtime) k = {std::int64_t(s.st_size), std::int64_t(s.st_mtime), sha256_file(path)};
    return k.digest;
}

bool level_folder(const std::string& name) {
    return starts(name, "level_") && name.size() > 6 && std::all_of(name.begin() + 6, name.end(), [](unsigned char c) { return std::isdigit(c); });
}

bool filled(const std::string& path) { const auto t = files::read(path); return t && !t->empty(); }

bool verified(const std::string& baked, const Json& stamp) {  // bakes.rs, verified_bake
    Json r;
    std::string error;
    if (!read_json(baked + "/bake-result.json", r, error) || !r["verified"].is(true)) return false;
    const bool global = stamp["profile"]["global_reflection_probe"].is_object(), automatic = stamp["reflections"].is(true);
    if (r["empty"].is(true)) return !global;
    if (r.has("environment")) { if (r["environment"].str() != "environment.orpe" || !filled(baked + "/environment.orpe")) return false; }
    else if (global || (automatic && !r["environment_unavailable"].is(true))) return false;
    if (r.has("brick_lookup") && !filled(baked + "/" + r["brick_lookup"].str("?"))) return false;
    if (!filled(baked + "/sparse.orpg") || !r["regions"].is_array()) return false;
    for (const Json& region : r["regions"].items) if (region.str().find('/') != std::string::npos || !ends(region.str(), ".orpg") || !filled(baked + "/" + region.str())) return false;
    return true;
}

bool same(const Json& stamp, const char* key, const std::string& file) {  // both missing is the same too
    return stamp[key].str() == digest_of(file);
}

}  // namespace

Bake bake_status(const Library& library, const Version& v, bool baker) {
    Bake out;
    out.baker = baker;
    const std::string data = library.paths().game_data(v.game), levels = data + "/port/" + v.name, probes = data + "/probes/" + v.name;
    Json report;
    std::string error;
    read_json(probes + "/bake-all-result.json", report, error);
    for (const std::string& name : files::list(levels)) {
        const std::string level = levels + "/" + name, baked = probes + "/" + name;
        if (!level_folder(name) || !files::exists(level + "/manifest.json")) continue;
        out.levels++;
        Json stamp;
        if (read_json(baked + "/openrac-bake.json", stamp, error) && same(stamp, "manifest_sha256", level + "/manifest.json") && same(stamp, "profile_sha256", level + "/probe-bake.json") &&
            same(stamp, "lighting_environments_sha256", level + "/lighting-environments.json") && same(stamp, "cutscene_cameras_sha256", level + "/bake-inputs/cutscene-cameras.json") &&
            verified(baked, stamp)) { out.ready++; continue; }
        const bool said = std::any_of(report["levels"].items.begin(), report["levels"].items.end(), [&](const Json& row) { return row["level"].str() == name && row["error"].kind == Json::Kind::String; });
        if (said || files::is_dir(probes + "/." + name + ".failed")) out.failed++;
        else if (files::is_dir(probes + "/." + name + ".partial")) out.partial++;
    }
    out.available = baker && out.levels > 0 && v.action("probe-bake");
    return out;
}

bool delete_bakes(const Library& library, const Version& v, std::string& error) {
    const std::string probes = library.paths().game_data(v.game) + "/probes/" + v.name;
    for (const std::string& name : files::list(probes)) {
        std::string level = name.substr(name[0] == '.' ? 1 : 0);
        for (const char* tail : {".partial", ".failed", ".previous"}) if (ends(level, tail)) level.resize(level.size() - std::strlen(tail));
        if (!level_folder(level) && name != "variants" && !starts(name, "bake-all-result.json") && name != "probe-bake.log" && name != "probe-bake.lock") {
            error = probes + " holds " + name + ", which is not a bake: nothing was deleted";
            return false;
        }
    }
    return files::remove_tree(probes, error);
}

}  // namespace enhanced

// ---- Fixes and changes

std::vector<DifferenceGroup> differences(const Paths& paths, const Version& v) {
    std::vector<DifferenceGroup> groups = {
        {"widescreen", "Widescreen fixes", "What a picture wider than 4:3 would lose at its sides. At 4:3 they change nothing.", {}},
        {"hud", "HUD and menu fixes", "What the HUD and the menus show, and how.", {}},
        {"gameplay", "Gameplay fixes", "Bugs and soft locks in how the game plays.", {}},
        {"limits", "Engine limits", "More room than a PlayStation 2 has, for busy effects and mods.", {}},
        {"guard", "Kept from crashing", "Where a PlayStation 2 carried on unnoticed but this version would crash. Always on: off would only bring the crash back.", {}},
        {"port", "Playing on a PC", "What comes with the game being a PC program.", {}},
    };
    Json file;
    std::string error;
    if (!read_json(paths.tools + "/port/game/" + v.game + "/differences.json", file, error)) return {};
    const std::string settings = files::read(paths.settings(v)).value_or("");
    for (const Json& d : file["differences"].items) {
        const Strings discs = strings(d["discs"]);
        if (std::find(discs.begin(), discs.end(), v.name) == discs.end()) continue;
        Difference e{d["id"].str(), d["kind"].str(), d["group"].str(), d["name"].str(), d["original"].str(), d["port"].str(), d["setting"]["key"].str()};
        e.normal = !d["setting"]["default"].is(false);
        e.on = e.key.empty() ? true : ini::read_switch(settings, e.key).value_or(e.normal);
        const std::string where = e.kind == "fix" || e.kind == "always" ? e.group : e.kind;
        for (DifferenceGroup& g : groups) if (g.id == where) g.entries.push_back(e);
    }
    groups.erase(std::remove_if(groups.begin(), groups.end(), [](const DifferenceGroup& g) { return g.entries.empty(); }), groups.end());
    return groups;
}

std::string DifferenceGroup::summary() const {
    const auto plural = [](int n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); };
    if (id == "guard" || id == "port") return plural(int(entries.size()), "change", "changes");
    int fixes = 0, off = 0;
    for (const Difference& e : entries) if (e.kind == "fix") { fixes++; off += !e.on; }
    const int always = int(entries.size()) - fixes;
    std::string out;
    if (fixes) out = off ? std::to_string(fixes - off) + " of " + plural(fixes, "fix", "fixes") + " on" : plural(fixes, "fix", "fixes") + (fixes == 1 ? ", on" : ", all on");
    if (always) out += (out.empty() ? "" : " \xc2\xb7 ") + std::to_string(always) + " always on";
    return out;
}

bool set_fix(const Paths& paths, const Version& v, const std::string& key, bool on, std::string& error) {
    return files::write_whole(paths.settings(v), ini::with_value(files::read(paths.settings(v)).value_or(""), key, on ? "1" : "0"), error);
}
