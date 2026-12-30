// SPDX-License-Identifier: GPL-3.0-or-later
#include "app.h"

#include "art.h"

#include <cerrno>
#include <cstring>
#include <dirent.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "host.h"
#include "logo.h"
#include "packs.h"
#include "texture_packs.h"

namespace {

// app.css's colours.
constexpr Colour kInk = Colour::hex(0x191919), kDeep = Colour::hex(0x121212), kPanel = Colour::hex(0x24221e), kPanelHi = Colour::hex(0x2c2a26), kRail = Colour::hex(0x131313);
constexpr Colour kAmber = Colour::hex(0xf5c040), kGold = Colour::hex(0xffe08f), kText = Colour::hex(0xe6e6eb), kBody = Colour::hex(0xcacad3), kSoft = Colour::hex(0xb4b4bf), kDim = Colour::hex(0x8b8b98);
constexpr Colour kBarTop = Colour::hex(0xe5a013), kBarBottom = Colour::hex(0xcd8300), kBarInk = Colour::hex(0x1b1206), kControl = Colour::hex(0x2e2c28), kControlHi = Colour::hex(0x363430);
constexpr Colour kOk = Colour::hex(0x8fd694), kErr = Colour::hex(0xff8a7a), kLine = Colour::hex(0xffffff, .09f);
constexpr Colour kOn = kInk.mix(kAmber, .22f);

struct Look { Colour from, to, glow; };  // themes.ts, palettes.json (accents)
Look look(const std::string& game) {
    if (game == "rac1") return {Colour::hex(0x3c7a3a), Colour::hex(0x12331f), kAmber};
    if (game == "rac2") return {Colour::hex(0x7a4d1a), Colour::hex(0x2a1a0c), Colour::hex(0x31b6e8)};
    if (game == "rac3") return {Colour::hex(0x25514f), Colour::hex(0x0d1f24), Colour::hex(0xffd23f)};
    if (game == "rac4") return {Colour::hex(0x7f1d1d), Colour::hex(0x0f1115), Colour::hex(0xff6b61)};
    if (game == "rac5") return {Colour::hex(0x223342), Colour::hex(0x131d26), Colour::hex(0x7aa8ff)};
    if (game == "rac6") return {Colour::hex(0x0369a1), Colour::hex(0x082f49), Colour::hex(0x5cc8fa)};
    return {Colour::hex(0x2c2a26), Colour::hex(0x191919), kAmber};
}

// Icon.svelte's drawings.
constexpr const char* kPlay = "M7 4.5v15l12-7.5z";
constexpr const char* kDisc = "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM12 9.5a2.5 2.5 0 1 0 0 5 2.5 2.5 0 0 0 0-5z";
constexpr const char* kX = "M6 6l12 12M18 6L6 18";
constexpr const char* kCheck = "M5 12.5l4.5 4.5L19 7.5";
constexpr const char* kNext = "M10 6l6 6-6 6";
constexpr const char* kArrow = "M14 6l-6 6 6 6";
constexpr const char* kWarn = "M12 4l9 16H3zM12 10v4.5M12 17.2v.3";
constexpr const char* kInfo = "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM12 11v6M12 7.6v.3";
constexpr const char* kDownload = "M12 4v11M7.5 11L12 15.5 16.5 11M5 19.5h14";
constexpr const char* kRefresh = "M20 11a8 8 0 0 0-14.7-4.3L4 8.5M4 4v4.5h4.5M4 13a8 8 0 0 0 14.7 4.3l1.3-1.8M20 20v-4.5h-4.5";
constexpr const char* kMore = "M5 11a1 1 0 1 0 0 2 1 1 0 0 0 0-2zM12 11a1 1 0 1 0 0 2 1 1 0 0 0 0-2zM19 11a1 1 0 1 0 0 2 1 1 0 0 0 0-2z";
constexpr const char* kTrash = "M4 7h16M9 7V4.5h6V7M6.5 7l1 12.5h9l1-12.5M10 11v5M14 11v5";
constexpr const char* kFolder = "M3 6.5A1.5 1.5 0 0 1 4.5 5H9l2 2.5h8.5A1.5 1.5 0 0 1 21 9v8.5a1.5 1.5 0 0 1-1.5 1.5h-15A1.5 1.5 0 0 1 3 17.5z";
constexpr const char* kLibrary = "M4 4h4v16H4zM10 4h4v16h-4zM15.5 5.2l3.8-1 4 15.4-3.8 1z";
constexpr const char* kEdit = "M4 20h4L19 9l-4-4L4 16zM13.5 6.5l4 4";
constexpr const char* kGear = "M12 8.5a3.5 3.5 0 1 0 0 7 3.5 3.5 0 0 0 0-7zM19 12l2-1.2-1.6-3.6-2.3.4-1.4-1.4.4-2.3L12.5 2.3 11.3 4.3h-.6L9.5 2.3 5.9 3.9l.4 2.3-1.4 1.4-2.3-.4L1 10.8 3 12l-2 1.2 1.6 3.6 2.3-.4 1.4 1.4-.4 2.3 3.6 1.6 1.2-2h.6l1.2 2 3.6-1.6-.4-2.3 1.4-1.4 2.3.4 1.6-3.6z";
constexpr const char* kBook = "M5 4.5h5.5A2.5 2.5 0 0 1 13 7v13a2 2 0 0 0-2-2H5zM19 4.5h-3.5A2.5 2.5 0 0 0 13 7v13a2 2 0 0 1 2-2h4z";

constexpr float kHeader = 104, kFoot = 1016, kRailWidth = 430, kLeft = 486, kRight = 1864, kWide = kRight - kLeft;

// discArt.ts: a Korean disc shows the Japanese print, a version without one the American.
std::string disc_print(const Version& v) {
    const std::string& n = v.name;
    std::string region = n.compare(0, 3, "pal") == 0 ? "pal" : n == "jp" || n == "ntsc-j" || n == "kr" || n == "ko" || n == "ntsc-k" ? "jp" : "ntsc";
    if (v.game == "rac6" && region == "jp") region = "ntsc";
    return v.game + "-" + region;
}

std::string plural(int n, const char* one, const char* many) { return std::to_string(n) + " " + (n == 1 ? one : many); }

}  // namespace

App::App(Library& library, Canvas& canvas) : m_library(library), c(canvas), m_images(library, library.paths().data + "/launcher/images.tsv") {
    m_baker = host_run_baker(0, nullptr, nullptr, nullptr, nullptr) >= 0;
    const std::string last = ini::read_value(files::read(library.paths().data + "/launcher/launcher.ini").value_or(""), "game").value_or("");
    for (std::size_t i = 0; i < library.games().size(); i++) if (library.games()[i].id == last) m_game = int(i);
    refresh();
    m_here = update::here(library.paths());
    m_channel = update::channel(library.paths());
    if (m_channel != "off") look_for_update(false);
    c.more_pictures(art::folder(library.paths()));
    m_art_wanted = art::wanted(library.paths());
    if (m_art_wanted) get_art();
    // Levels that stopped or failed runs left (extract.py names their folders .VERSION-...): removed bit by bit beside
    // everything else, as the console takes minutes for their thousands of files. Listed now, before a job makes its own.
    std::vector<std::string> left;
    for (const Game& g : library.games()) {
        for (const char* in : {"/port", "/iso_data"}) {
            const std::string port = library.paths().game_data(g.id) + in;
            for (const std::string& name : files::list(port)) if (name.size() > 2 && name[0] == '.' && name.find('-') != std::string::npos && name.compare(0, 11, ".in-memory-") != 0) left.push_back(port + "/" + name);
        }
    }
    // What the last update moved aside (ps5_update.py).
    {
        Json param;
        std::string error, places = host_app_places();
        const std::string title = Json::parse(files::read(library.paths().app + "/sce_sys/param.json").value_or(""), param, error) ? param["titleId"].str() : "";
        for (std::size_t from = 0; !title.empty() && from < places.size();) {
            const std::size_t to = std::min(places.find('\n', from), places.size());
            if (const std::string spare = places.substr(from, to - from) + "/" + title + "/.update"; files::is_dir(spare)) left.push_back(spare);
            from = to + 1;
        }
    }
    if (!left.empty()) m_sweeper = std::thread([this, left = std::move(left)] {
        std::string error;
        for (const std::string& path : left) {
            host_log(("removing " + path + ", left by a run that did not end").c_str());
            const bool ok = files::remove_tree(path, error, [this] {
                while (m_jobs.busy() && !m_leaving) std::this_thread::sleep_for(std::chrono::milliseconds(200));
                return !m_leaving;
            });
            host_log(ok ? "removed" : error.c_str());
            if (m_leaving) return;
        }
    });
}

App::~App() {
    m_leaving = true;
    if (m_checker.joinable()) m_checker.join();
    if (m_artist.joinable()) m_artist.join();
    if (m_sweeper.joinable()) m_sweeper.join();
}

// ---- what is there

void App::refresh() {
    m_found = m_images.found();
    m_free = host_free_space(m_library.paths().data.c_str());
    m_states.clear();
    for (const Game& g : m_library.games()) m_states.push_back(state_of(g));
    read_page();
}

std::string App::text_of_settings() const { return files::read(m_library.paths().settings(*m_states[std::size_t(m_game)].v)).value_or(""); }

void App::read_page() {
    const Version& v = *here().v;
    m_settings = text_of_settings();
    m_fixes = differences(m_library.paths(), v);
    m_pack.clear();
    if (m_page == Page::Mods) if (const std::string on = texture_packs::chosen(m_library.paths(), v); !on.empty()) {
        m_pack = "On";
        for (const auto& p : texture_packs::installed(m_library.paths(), v)) if (p.path == on) m_pack = p.name;
    }
    if (m_page == Page::Enhanced || m_page == Page::Mods) {
        m_bake = enhanced::supported(v) ? enhanced::bake_status(m_library, v, m_baker) : Bake{};
        m_bake_of = v.key;
    }
}

// OpenRAC writes active/<game>/data/crashes/crash-<date>_<time>.txt: the newest, if it came after the one put away last.
std::string App::new_crash(const std::string& game) const {
    std::string last;
    for (const std::string& name : files::list(m_library.paths().game_data(game) + "/crashes"))
        if (name.compare(0, 6, "crash-") == 0 && name.size() > 10 && name.compare(name.size() - 4, 4, ".txt") == 0) last = std::max(last, name);
    const std::string seen = ini::read_value(files::read(m_library.paths().data + "/launcher/launcher.ini").value_or(""), "crash_seen_" + game).value_or("");
    return last > seen ? last : "";
}

GameState App::state_of(const Game& g) const {
    GameState s;
    s.game = &g;
    s.v = &m_library.chosen(g, m_found);
    const Version& v = *s.v;
    const Action* play = v.action("play");
    const Action* levels = v.action("port-levels");
    s.set_up = m_library.installed(g.id);
    s.crash = new_crash(g.id);
    s.planned = !play || play->state == "planned";
    s.program = m_library.has_program(v);
    s.levels_ready = !levels || m_library.done(v, *levels);
    s.image = m_library.disc_of(v, m_found);
    const bool files_ready = files::exists(m_library.paths().game_data(g.id) + "/iso_data/" + g.id + "/sectors.tsv");
    const JobView job = m_jobs.view();
    using K = GameState::Kind;
    using T = GameState::Tone;
    const Image* found = m_library.image_of(v.key, m_found);
    // 1 GB of levels, and some room: the disc is read from the player's image.
    s.needs = (s.planned ? 0 : 1'300'000'000) + 100'000'000;

    if (job.state == JobView::State::Running && job.version == v.key && job.kind == "setup") {
        s.kind = K::Working; s.label = "Stop"; s.icon = kX; s.hint = job.phase; s.tone = T::Warn;
        s.status = job.step == 1 && !s.set_up.there ? "Setting up\xe2\x80\xa6" : "Getting ready\xe2\x80\xa6";
        return s;
    }
    if (!s.set_up.there) {
        s.kind = K::SetUp;
        s.icon = kDisc;
        s.label = found ? "Setup" : "Setup from your disc";
        const bool later = s.planned || !s.program;
        s.primary = !later;
        s.hint = found ? "Found: " + found->name + ". Keep it there: the game reads it as you play." : "Put the image (.iso) of your own disc in " + m_library.paths().images() + ". OpenRAC never downloads a game.";
        if (later) s.hint = "Not playable yet. You can run Setup now, so it is ready later." + (found ? "" : " Put the image (.iso) of your own disc in " + m_library.paths().images() + ".");
        s.status = later ? "Not playable yet" : found ? "Ready for Setup" : "No setup yet";
        if (!found) for (const Image& i : m_found) if (i.part && i.key == v.key) {
            s.hint = std::string(later ? "Not playable yet. " : "") + i.name + " is not whole: " + size_text(i.size) + " of " + size_text(v.disc_size) + ". Wait for the copy to finish, or copy it again.";
            if (!later) s.status = "Image not whole yet";
        }
        s.tone = later ? T::Info : T::Warn;
        return s;
    }
    if (s.planned || !s.program) {
        s.kind = K::Unavailable;
        s.icon = kPlay;
        s.disabled = true;
        s.label = "Not playable yet";
        s.hint = s.planned ? "Setup done. The PS5 port is not ready yet." : "Setup done. This version of the app has no program for the " + region_label(v.name) + " disc yet.";
        s.status = "Not playable yet";
        return s;
    }
    // The image got another name or place: the game is told; it is gone: it has to come back.
    bool lost = !s.set_up.reads.empty() && !s.set_up.reads_there;
    if (std::string error; lost && !s.image.empty() && m_library.read_from(v, s.image, error)) lost = false;
    if (!files_ready || !s.levels_ready || lost) {
        s.icon = kDisc;
        s.tone = T::Warn;
        if (s.image.empty() || lost) {
            s.kind = K::FindDisc;
            s.label = "Find disc image";
            s.hint = std::string(lost ? "The game" : "The next step") + " reads your disc image, and it is not where it was. Put it in " + m_library.paths().images() + ".";
            s.status = "Disc image not found";
            s.primary = true;
            return s;
        }
        s.kind = K::Levels;
        s.primary = true;
        s.label = files_ready ? "Get Levels" : "Unpack";
        s.hint = files_ready ? "Reads the levels from your disc so the game can draw them. A few minutes and 1 GB, once."
                             : "Checks your disc image, then gets the levels ready. A few minutes, once.";
        s.status = files_ready ? "Needs its levels" : "Needs the disc's files";
        return s;
    }
    if (const std::string need = m_library.missing(v, *play); !need.empty()) {
        s.kind = K::Blocked;
        s.icon = kPlay;
        s.label = "Play";
        s.disabled = true;
        s.hint = "Not ready: it needs " + need + ".";
        s.status = "Not ready";
        s.tone = T::Warn;
        return s;
    }
    s.kind = K::Play;
    s.icon = kPlay;
    s.label = "Play";
    s.primary = true;
    s.status = !s.crash.empty() ? "Crashed last time" : "Ready to play";  // an early port too, as OpenRAC's list says; its page has the warning
    s.tone = s.crash.empty() ? T::Ok : T::Warn;
    return s;
}

// ---- updates

void App::look_for_update(bool asked) {
    m_update_asked = asked;
    if (m_checking || m_jobs.busy() || m_here.build.empty()) return;
    if (m_checker.joinable()) m_checker.join();
    m_checking = 1;
    m_checker = std::thread([this, channel = m_channel == "off" ? std::string("stable") : m_channel] {
        m_checked = update::newest(m_library.paths(), channel, [this] { return !m_leaving; }, m_checked_error);
        host_log(("updates, " + channel + ": " + (m_checked.build.empty() ? m_checked_error.empty() ? "nothing published" : m_checked_error : "build " + m_checked.build)).c_str());
        m_checking = 2;
    });
}

void App::get_art() {
    if (m_art_busy) return;
    if (m_artist.joinable()) m_artist.join();
    m_art_stop = false;
    if (art::complete(m_library.paths())) return;
    m_art_busy = true;
    m_artist = std::thread([this] {
        std::string error;
        const int missing = art::fetch(m_library.paths(), [this] { return !m_leaving && !m_art_stop; }, [this] { m_art_came++; }, error);
        if (missing) host_log(("artwork: " + std::to_string(missing) + " not there yet, " + (error.empty() ? "stopped" : error)).c_str());
        m_art_busy = false;
    });
}

void App::get_update() {
    if (m_jobs.busy()) { toast("Wait until \"" + m_jobs.view().title + "\" is done, or stop it.", true); return; }
    const update::Release r = m_new;
    std::string words = "OpenRAC " + r.openrac + ", " + size_text(r.size) + " to download. Your games, levels, lighting, saves and settings stay as they are.";
    if (!r.notes.empty()) words += "\n";
    for (const std::string& n : r.notes) words += "\n\xe2\x80\xa2 " + n;
    ask("Update to build " + r.build, words, {{"Update", [this, r] {
        const Paths paths = m_library.paths();
        const std::uint64_t free = host_free_space(paths.data.c_str());
        if (free && free < r.size * 3) { toast("The update needs about " + size_text(r.size * 3) + " free.", true); return; }
        const std::string zip = paths.data + "/launcher/update.zip";
        Step get{"update-get", "Downloading build " + r.build};
        get.to = r.size;
        get.own = [paths, r, zip](const auto& line, const auto& go_on) {
            std::string error;
            double last = 0;
            const auto at = [&](std::uint64_t n) { const double now = double(SDL_GetTicks()) / 1000; if (now - last > .25) { last = now; line("openrac-copied: " + std::to_string(n)); } };
            if (update::download(paths, r, zip, go_on, at, error)) { line("downloaded and checked"); return 0; }
            line("error 7000: " + error);
            return 1;
        };
        Step put{"update-put", "Unpacking and checking"};
        put.script = "python/ps5_update.py";
        Json param;
        std::string error;
        const std::string title = Json::parse(files::read(paths.app + "/sce_sys/param.json").value_or(""), param, error) ? param["titleId"].str("PPSA94793") : "PPSA94793";
        put.args = {zip, paths.app, title};
        std::string places = host_app_places();
        for (std::size_t from = 0; from < places.size();) { const std::size_t to = std::min(places.find('\n', from), places.size()); put.args.push_back(places.substr(from, to - from)); from = to + 1; }
        Version app;
        app.game = app.key = "app";
        m_details = false;
        m_jobs.start("update", app, "Update to build " + r.build, {std::move(get), std::move(put)});
        go(Page::Settings);
    }, true}, {"Not now", [] {}}});
}

// OpenRAC's unlock.ts: five clicks on the logo. A controller has none: five quick presses of Triangle.
void App::unlock_games() {
    m_found_clicks = m_now - m_found_at <= 1 ? m_found_clicks + 1 : 1;
    m_found_at = m_now;
    if (m_found_clicks < 5) return;
    m_found_clicks = 0;
    Strings ids = unlocked(m_library.paths()), titles;
    for (const Game& g : m_library.games()) if (std::any_of(g.versions.begin(), g.versions.end(), [](const Version& v) { return v.locked; })) { ids.push_back(g.id); titles.push_back(g.title); }
    if (titles.empty()) return;
    if (m_jobs.busy()) { toast("Wait until \"" + m_jobs.view().title + "\" is done, or stop it.", true); return; }
    std::string all, error;
    for (const std::string& id : ids) if (!id.empty()) all += (all.empty() ? "" : ",") + id;
    const std::string path = m_library.paths().data + "/launcher/launcher.ini";
    if (!files::write_whole(path, ini::with_value(files::read(path).value_or(""), "games_unlocked", all), error) || !m_library.load(error)) { toast(error, true); return; }
    refresh();
    toast("You found it: " + titles.front() + " is unlocked.");
}

// ---- doing

void App::toast(std::string text, bool bad) {
    m_toast = std::move(text);
    m_toast_bad = bad;
    m_toast_until = m_now + (bad ? 8 : 4);
}

void App::choose_pack(const std::string& path) {
    const Version& v = *here().v;
    std::string error;
    const std::string why = path.empty() ? "" : texture_packs::trouble(path);
    if (!texture_packs::choose(m_library.paths(), v, path, error)) toast(error, true);
    else if (!why.empty()) toast(why, true);
    else toast(path.empty() ? "The game shows its own textures." : "The pack shows the next time you play.");
    read_page();
}

// Packs made for PCSX2: OpenRAC shows one at a time.
void App::texture_pack_list() {
    const Version& v = *here().v;
    const Paths& paths = m_library.paths();
    files::make_dirs(texture_packs::folder(paths));
    const auto have = texture_packs::installed(paths, v);
    const std::string on = texture_packs::chosen(paths, v);
    std::vector<Button> b;
    if (!on.empty()) b.push_back({"Off: the game's own textures", [this] { choose_pack(""); }});
    for (const auto& p : have) {
        if (p.path != on) b.push_back({"Use " + p.name, [this, p] { choose_pack(p.path); }});
        else b.push_back({p.name + ": on", [] {}});
    }
    if (!m_jobs.busy()) {
        for (const auto& a : texture_packs::archives(paths, v)) b.push_back({"Install " + a.name + " (" + size_text(a.size) + ")", [this, &v, paths, a] {
            Step s{"texture-pack", "Unpacking the texture pack"};
            s.own = [paths, v, a](const auto& line, const auto& go_on) {
                std::string made, error;
                const std::string dir = texture_packs::place(paths, v);
                if (const int e = packs::install(dir, v.game, a.path, made, line, go_on)) return e;
                if (texture_packs::choose(paths, v, dir + "/" + made + "/textures", error)) return 0;
                line("error: " + error);
                return 1;
            };
            m_jobs.start("pack", v, a.name, {std::move(s)});
        }});
        for (const auto& p : have) if (p.ours) b.push_back({"Delete " + p.name, [this, &v, paths, p] {
            Step s{"texture-pack-delete", "Deleting the texture pack"};
            s.own = [paths, v, p](const auto& line, const auto&) { std::string error; if (texture_packs::remove(paths, v, p, error)) return 0; line("error: " + error); return 1; };
            m_jobs.start("pack", v, "Deleting " + p.name, {std::move(s)});
        }, false, true});
    }
    b.push_back({"Close", [] {}});
    ask("Texture packs", std::string("Packs made for PCSX2, for ") + v.serial + ". Those you installed in the RAC-RS app show here too and are used from there." +
        "\n\nTo add one, put its .7z or .zip file into " + texture_packs::folder(paths) + " or on a USB drive.", std::move(b), true);
}

void App::ask(std::string title, std::string text, std::vector<Button> buttons, bool list) {
    m_dialog = std::make_unique<Dialog>(Dialog{std::move(title), std::move(text), std::move(buttons), list});
    std::size_t first = 0;  // a question that deletes starts on the way out
    if (!list) for (std::size_t i = 0; i < m_dialog->buttons.size(); i++) if (m_dialog->buttons[0].danger && m_dialog->buttons[i].primary) first = i;
    m_focus[focus_key(2)] = "=" + std::to_string(first);
    m_opened = m_now;
}

void App::go(Page p) {
    if (p == m_page) return;
    m_page = p;
    m_scroll = m_scroll_to = 0;
    m_setting.clear();
    const bool with_rail = p == Page::Games || p == Page::Mods;
    m_zone = with_rail && m_zone == 0 ? 0 : 1;
    m_opened = m_now;
    m_before.clear();
    read_page();
}

void App::pick(int game) {
    if (game == m_game) return;
    m_game = game;
    m_scroll = m_scroll_to = 0;
    m_details = false;
    m_opened = m_now;
    read_page();
    std::string error;
    const std::string ini = m_library.paths().data + "/launcher/launcher.ini";
    files::write_whole(ini, ini::with_value(files::read(ini).value_or(""), "game", here().game->id), error);
}

void App::play() {
    if (m_jobs.busy()) { toast("Wait until \"" + m_jobs.view().title + "\" is done, or stop it.", true); return; }
    const Version& v = *here().v;
    std::string error;
    const Strings args = m_library.play_args(v, error);
    if (args.empty()) { toast(error, true); return; }
    std::vector<const char*> argv;
    std::string said = "play " + v.id();
    for (const std::string& a : args) { argv.push_back(a.c_str()); said += " " + a; }
    host_log(said.c_str());
    const int e = host_play(v.id().c_str(), int(argv.size()), argv.data());
    char t[64];
    std::snprintf(t, sizeof t, "The game could not be started (0x%08x).", unsigned(e));
    toast(t, true);
}

// Levels that are not ready (another version's, or a copy that is not whole) are moved beside, so that OpenRAC's tool,
// which writes over nothing it does not know, makes new ones.
static void move_old_levels(const std::string& folder) {
    if (!files::exists(folder)) return;
    DIR* d = opendir(folder.c_str());
    std::string names;
    int n = 0;
    if (d) {
        while (const dirent* e = readdir(d)) if (e->d_name[0] != '.' && ++n <= 30) names += std::string(" ") + e->d_name;
        closedir(d);
    }
    host_log(("levels that are not ready: " + folder + ": " + std::to_string(n) + " entries:" + names).c_str());
    if (!n) return;
    // Levels this launcher wrote are made again from the disc: named so that the next start removes them. Any others are kept.
    const bool own = files::exists(folder + "/levels.pack");
    const std::size_t slash = folder.rfind('/');
    for (int i = 0; i < 20; i++) {
        const std::string to = own ? folder.substr(0, slash + 1) + "." + folder.substr(slash + 1) + "-old" + std::to_string(i) : folder + ".old" + (i ? std::to_string(i) : "");
        if (files::exists(to)) continue;
        const int e = std::rename(folder.c_str(), to.c_str());
        host_log((std::string("moved to ") + to + ": " + (e ? std::strerror(errno) : "ok")).c_str());
        return;
    }
}

std::vector<Step> App::level_steps(const Version& v, const std::string& disc) const {
    std::vector<Step> out;
    const Action* levels = v.action("port-levels");
    std::string error;
    if (!levels) return out;
    auto p = m_library.plan(v, *levels, disc, error);
    if (!p || p->args.empty()) return out;
    const std::string script = p->args.front();
    out.push_back({"port-levels", "Reading the levels from your disc", false, script, Strings(p->args.begin() + 1, p->args.end()), "", 0});
    return out;
}

void App::set_up(bool then_play) {
    GameState& s = here();
    const Version& v = *s.v;
    const std::string dir = m_library.paths().images();
    if (s.image.empty()) {
        std::string text = "Copy the image (.iso) of your own disc to this folder on the PS5:\n" + dir + "\nIt is found here by itself; its name does not matter.";
        for (const Image& i : m_found) if (i.part && i.key.substr(0, v.game.size() + 1) == v.game + "/") text += "\n" + i.name + " is there, but it is smaller than the disc: it is still being copied, or damaged.";
        ask("Setup from your disc", text, {{"Look again", [this] { m_looked = -100; }, true}, {"Close", [] {}}});
        return;
    }
    if (m_jobs.busy()) { toast("Wait until \"" + m_jobs.view().title + "\" is done, or stop it.", true); return; }
    m_free = host_free_space(m_library.paths().data.c_str());
    if (m_free && m_free < s.needs) {
        ask("Not enough space", s.game->title + " needs about " + size_text(s.needs) + ", and " + size_text(m_free) + " is free. Remove another game's set-up, or something else on the PS5, and try again.", {{"Close", [] {}, true}});
        return;
    }
    const Plan p = m_library.plan_extract(v, s.image);
    const Image* image = m_library.image_of(v.key, m_found);
    std::vector<Step> steps = {{"disc-files", "Setting up from your disc", false, p.args.front(), Strings(p.args.begin() + 1, p.args.end()), m_library.paths().game_data(v.game) + "/iso_data/_temp", image ? image->size : v.disc_size}};
    if (!s.planned && !s.levels_ready) move_old_levels(m_library.paths().game_data(v.game) + "/port/" + v.name);
    if (!s.planned && !s.levels_ready) for (Step& more : level_steps(v, s.image)) steps.push_back(std::move(more));
    m_then_play = then_play;
    m_details = false;
    m_jobs.start("setup", v, "Setup: " + s.game->title, std::move(steps));
    refresh();
}

void App::read_levels(bool then_play) {
    GameState& s = here();
    if (m_jobs.busy()) { toast("Wait until \"" + m_jobs.view().title + "\" is done, or stop it.", true); return; }
    if (s.image.empty()) { set_up(false); return; }
    auto steps = level_steps(*s.v, s.image);
    if (steps.empty()) return;
    move_old_levels(m_library.paths().game_data(s.v->game) + "/port/" + s.v->name);
    m_then_play = then_play;
    m_jobs.start("setup", *s.v, "Levels: " + s.game->title, std::move(steps));
    refresh();
}

void App::main_action() {
    GameState& s = here();
    using K = GameState::Kind;
    switch (s.kind) {
        case K::Play: {
            const Action* a = s.v->action("play");
            if (a && !a->warning.empty()) ask(s.game->title, a->warning, {{"Play anyway", [this] { play(); }, true}, {"Cancel", [] {}}});
            else play();
            break;
        }
        case K::Working: m_jobs.stop(); break;
        case K::Levels:
            if (files::exists(m_library.paths().game_data(s.v->game) + "/iso_data/" + s.v->game + "/sectors.tsv")) read_levels(false);
            else set_up(false);
            break;
        case K::SetUp: case K::FindDisc: set_up(false); break;
        default: break;
    }
}

void App::ended() {
    const JobView j = m_jobs.view();
    const bool good = j.state == JobView::State::Done;
    refresh();
    if (j.kind == "update") {
        if (good) {
            m_replaced = true;
            ask("The update is ready", "OpenRAC starts again with the new version.", {{"Restart now", [this] {
                const int e = host_restart();
                char t[90];
                std::snprintf(t, sizeof t, "Close OpenRAC and open it again (0x%08x).", unsigned(e));
                toast(t, true);
            }, true}});
        }
    } else if (j.kind == "bake") {
        const bool wanted = m_better == j.version;
        m_better.clear();
        // Classic stays unless every level's lighting is ready (PluginsPanel.svelte, bakeEnded).
        if (const Version* v = m_library.version(j.version); v && good) {
            const Bake b = enhanced::bake_status(m_library, *v, m_baker);
            std::string error;
            if (wanted && b.levels && b.ready >= b.levels) enhanced::set_enabled(m_library.paths(), *v, true, "balanced", error);
            if (b.levels && b.ready >= b.levels) toast("The lighting is ready."); else toast("Lighting ready for " + std::to_string(b.ready) + " of " + std::to_string(b.levels) + " levels.");
        }
        read_page();
    } else if (j.kind == "pack") {
        if (good) toast(j.title + ": done.");
        read_page();
    } else if (good) {
        const bool this_one = here().v->key == j.version;
        if (m_then_play && this_one && here().kind == GameState::Kind::Play) play();
        else if (const Version* v = m_library.version(j.version)) for (const GameState& s : m_states)
            if (s.v == v) toast(j.title + (s.kind == GameState::Kind::Play ? " is done. Ready to play." : " is done."));
    }
    if (j.state == JobView::State::Stopped) { toast("Stopped. It starts again from the beginning next time."); m_jobs.forget(); }
    else if (good) m_jobs.forget();
    m_then_play = false;
}

void App::prepare_lighting() {
    const Version& v = *here().v;
    if (m_jobs.busy()) { toast("Wait until \"" + m_jobs.view().title + "\" is done, or stop it.", true); return; }
    const Action* a = v.action("probe-bake");
    std::string error;
    if (!a) return;
    const auto p = m_library.plan(v, *a, "", error);
    if (!p) { toast(error, true); return; }
    m_details = false;
    m_jobs.start("bake", v, "Lighting: " + here().game->title, {{"probe-bake", "Preparing the enhanced lighting", true, "", p->args, "", 0}});
}

void App::set_enhanced(bool on) {
    const Version& v = *here().v;
    const Bake b = enhanced::bake_status(m_library, v, m_baker);
    const bool unbaked = on && b.ready < b.levels;
    const auto write = [this, &v](bool on, const char* preset) {
        std::string error;
        if (!enhanced::set_enabled(m_library.paths(), v, on, preset, error)) toast(error, true);
        read_page();
    };
    if (unbaked && b.available) {
        ask("Enhanced graphics",
            "Classic: the game's own light with modern shadows. Ready now, and the fastest.\n\nBetter lighting: light that bounces off the world. First the lighting is prepared from your levels, which takes a while; until then, and if it fails, the game plays in Classic.",
            {{"Better lighting", [this, write, &v] { write(true, "classic"); m_better = v.key; prepare_lighting(); }, true}, {"Classic now", [write] { write(true, "classic"); }}});
        return;
    }
    write(on, unbaked || (on && !b.levels) ? "classic" : nullptr);
}

void App::change(const Setting& s, int by) {
    const std::string now = enhanced::read(m_settings, s);
    std::string to;
    if (s.kind == "bool") to = now == "1" ? "0" : "1";
    else if (s.kind == "choice") {
        int at = 0;
        const int n = int(s.choices.size());
        for (int i = 0; i < n; i++) if (s.choices[std::size_t(i)].value == now) at = i;
        to = s.choices[std::size_t(((at + by) % n + n) % n)].value;
    } else {
        const double step = std::max(s.step, 0.05), x = std::clamp(std::round((std::strtod(now.c_str(), nullptr) + by * step) / s.step) * s.step, s.min, s.max);
        char t[32];
        std::snprintf(t, sizeof t, "%.3f", x);
        to = t;
        while (to.back() == '0') to.pop_back();
        if (to.back() == '.') to.pop_back();
    }
    std::string error;
    if (!enhanced::set(m_library.paths(), *here().v, s.key, to, error)) toast(error, true);
    m_settings = text_of_settings();
}

void App::more() {
    GameState& s = here();
    std::vector<Button> b;
    const bool busy = m_jobs.busy();
    if (s.set_up.there && !busy) {
        if (s.v->action("port-levels") && !s.planned) b.push_back({"Read the levels again", [this] { read_levels(false); }});
        b.push_back({"Run Setup again", [this] {
            GameState& now = here();
            if (now.image.empty()) { set_up(false); return; }
            now.levels_ready = false;  // read again too, from the same disc
            set_up(false);
        }});
        b.push_back({"Remove the setup", [this] {
            const std::string name = here().game->short_name;
            ask("Remove the " + name + " setup?", std::string("This deletes the game's files, its levels and any lighting prepared for it from OpenRAC's folder. ") +
                (m_library.image_of(here().v->key, m_found) ? "Your disc image and saves stay. You can run Setup again any time."
                                                            : "Your saves stay. The disc image is not in " + m_library.paths().images() + ", so put it there before you run Setup again."),
                {{"Remove", [this] {
                      std::string error;
                      if (m_library.uninstall(*here().v, error)) toast("The setup is removed."); else toast(error, true);
                      refresh();
                  }, false, true}, {"Cancel", [] {}, true}});
        }, false, true});
    }
    b.push_back({"Look for disc images", [this] { m_looked = -100; toast("Looking in " + m_library.paths().images()); }});
    b.push_back({"Close", [] {}});
    std::string text = s.v->region + ", " + s.v->serial;
    if (s.set_up.there) text += "\nSet up from " + (s.set_up.image.empty() ? "your disc" : s.set_up.image);
    ask(s.game->title, text, std::move(b), true);
}

// ---- the controller

std::string App::focus_key(int zone) const { return zone == 0 ? "list" : zone == 2 ? "dialog" : "p" + std::to_string(int(m_page)); }

const App::Item* App::focused() const {
    const auto it = m_focus.find(focus_key(zone()));
    if (it == m_focus.end()) return nullptr;
    for (const Item& i : m_before) if (i.zone == zone() && i.id == it->second) return &i;
    return nullptr;
}

void App::move(Key k) {
    const Item* from = focused();
    if (!from) {  // the first one there is
        for (const Item& i : m_before) if (i.zone == zone()) { focus() = i.id; return; }
        return;
    }
    if (from->turn && (k == Key::Left || k == Key::Right)) { from->turn(k == Key::Right ? 1 : -1); return; }
    const float x = from->at.x + from->at.w / 2, y = from->at.y + from->at.h / 2;
    const Item* best = nullptr;
    float least = 1e9f;
    for (const Item& i : m_before) {
        if (i.zone != zone() || i.id == from->id) continue;
        const float dx = i.at.x + i.at.w / 2 - x, dy = i.at.y + i.at.h / 2 - y;
        const bool across = k == Key::Left || k == Key::Right;
        const float ahead = k == Key::Left ? -dx : k == Key::Right ? dx : k == Key::Up ? -dy : dy;
        // How far apart they are the other way: nothing while they overlap.
        const float gap = across ? std::max(0.f, std::fabs(dy) - (i.at.h + from->at.h) / 2) : std::max(0.f, std::fabs(dx) - (i.at.w + from->at.w) / 2);
        if (ahead <= 4 || (across && gap > 0)) continue;
        const float cost = ahead + gap * 3 + (across ? std::fabs(dy) : std::fabs(i.at.x - from->at.x)) * .05f;
        if (cost < least) { least = cost; best = &i; }
    }
    const bool with_rail = m_page == Page::Games || m_page == Page::Mods;
    if (best) {
        focus() = best->id;
        if (m_zone == 0 && !m_dialog) pick(std::atoi(best->id.c_str() + 1));
    } else if (!m_dialog && k == Key::Right && m_zone == 0) { m_zone = 1; if (!focused()) for (const Item& i : m_before) if (i.zone == 1) { focus() = i.id; break; } if (!focused()) m_zone = 0; }
    else if (!m_dialog && k == Key::Left && m_zone == 1 && with_rail) m_zone = 0;
    m_moved = m_now;
}

void App::key(Key k) {
    m_moved = m_now;
    switch (k) {
        case Key::Up: case Key::Down: case Key::Left: case Key::Right: move(k); break;
        case Key::Ok:
            if (m_zone == 0 && !m_dialog) { move(Key::Right); if (m_page == Page::Games && m_zone == 1) m_focus[focus_key(1)] = "main"; break; }
            if (const Item* i = focused(); i && i->ok) { const auto run = i->ok; run(); }
            break;
        case Key::Triangle: if (!m_dialog) unlock_games(); break;
        case Key::Square:
            if (const Item* i = focused(); i && i->square) { const auto run = i->square; run(); }
            break;
        case Key::Back:
            if (m_dialog) m_dialog.reset();
            else if (m_page == Page::Fixes) go(Page::Games);
            else if (m_page == Page::Enhanced) go(Page::Mods);
            else if (m_page == Page::Licences) go(Page::Settings);
            else if (m_page == Page::Settings) go(Page::Games);
            else if (m_zone == 1) m_zone = 0;
            break;
        case Key::L1: case Key::R1: {
            if (m_dialog) break;
            constexpr Page tabs[3] = {Page::Games, Page::Mods, Page::Settings};
            const int at = m_page == Page::Games || m_page == Page::Fixes ? 0 : m_page == Page::Mods || m_page == Page::Enhanced ? 1 : 2;
            go(tabs[(at + (k == Key::R1 ? 1 : 2)) % 3]);
            break;
        }
        case Key::Options: if (!m_dialog && (m_page == Page::Games || m_page == Page::Mods)) more(); break;
        default: break;
    }
}

bool App::still() const { return m_now - m_moved > 2 && m_now - m_opened > 2 && std::fabs(m_scroll - m_scroll_to) < .5f; }

// ---- pieces

bool App::item(const std::string& id, SDL_FRect at, std::function<void()> ok, std::function<void()> square, std::function<void(int)> turn) {
    const int z = m_dialog && id[0] == '=' ? 2 : id[0] == 'g' && at.x < kRailWidth ? 0 : 1;
    m_items.push_back({id, at, z, std::move(ok), std::move(square), std::move(turn)});
    std::string& f = m_focus[focus_key(z)];
    if (f.empty()) f = id;
    return z == zone() && f == id;
}

void App::focus_ring(const std::string& id, SDL_FRect a, float r) {
    const int z = m_dialog && id[0] == '=' ? 2 : id[0] == 'g' && a.x < kRailWidth ? 0 : 1;
    const auto it = m_focus.find(focus_key(z));
    if (z == zone() && it != m_focus.end() && it->second == id) c.ring(a.x - 6, a.y - 6, a.w + 12, a.h + 12, r + 6, 3, kAmber);
}

void App::panel(float x, float y, float w, float h, bool lit) { m_panels.push_back({x, y, w, h}); c.round(x, y, w, h, 12, lit ? kPanelHi : kPanel); }

float App::button(const std::string& id, float x, float y, const std::string& label, const char* icon, std::function<void()> run, int style, float h, float w) {
    const float size = h * (h > 80 ? .36f : .37f), side = h * .44f, glyph = icon ? h * .46f : 0, gap = icon ? h * .18f : 0;
    const float words = c.width(Font::SemiBold, size, label), wide = std::max(w, side * 2 + glyph + gap + words);
    const SDL_FRect at{x, y, wide, h};
    // 4: off for a moment, as while a check runs. The player stays on it instead of being moved to the next thing.
    const bool waits = style == 4 && m_focus[focus_key(1)] == id, on = style < 3 ? item(id, at, std::move(run)) : waits ? item(id, at, {}) : false;
    if (style == 4) style = 3;
    const Colour ground = style == 1 ? (on ? kGold : kAmber) : style == 3 ? kControl.alpha(.6f) : on ? kControlHi : kControl;
    const Colour ink = style == 1 ? kBarInk : style == 2 ? kErr : style == 3 ? kDim : kText;
    c.round(x, y, wide, h, 10, ground);
    const float from = x + (wide - glyph - gap - words) / 2;
    if (icon) c.icon(icon, from, y + (h - glyph) / 2, glyph, ink, 24, 2);
    c.text(Font::SemiBold, size, from + glyph + gap, y + h / 2, label, ink);
    if (style != 3 || waits) focus_ring(id, at, 10);
    return wide;
}

void App::toggle(float x, float y, bool on) {  // y: its middle
    c.round(x, y - 19, 70, 38, 19, on ? kOn : kDeep);
    c.round(x + (on ? 37 : 5), y - 14, 28, 28, 14, on ? kAmber : kDim);
}

void App::chip(float x, float y, const std::string& text, Colour ink, Align align) {
    const float w = c.width(Font::Medium, 20, text) + 28;
    if (align == Align::Right) x -= w;
    c.round(x, y - 18, w, 36, 6, kDeep);
    c.text(Font::Medium, 20, x + 14, y, text, ink);
}

void App::mark(float x, float y, float h, Colour ink) {
    // Around what the mark really draws, its ears too: the logo's own box is for lines of text.
    c.fill({kLogoMark, std::end(kLogoMark)}, x, y, h, ink, kLogoMarkBox);
}

float App::notice(float x, float y, float w, const std::string& text, bool bad, float room) {  // room: kept free at its right
    const auto lines = c.wrap(Font::Regular, 24, text, w - 116 - room);
    const float h = std::max(1.f, float(lines.size())) * 34 + 38;
    c.round(x, y, w, h, 12, kPanel.mix(bad ? kErr : kAmber, .09f));
    c.icon(bad ? kWarn : kInfo, x + 26, y + 36 - 16, 34, bad ? kErr : kAmber);
    for (std::size_t i = 0; i < lines.size(); i++) c.text(Font::Regular, 24, x + 82, y + 36 + float(i) * 34, lines[i], kBody);
    return h;
}

void App::head(float x, float& y, const std::string& title, const std::string& crumb) {
    if (!crumb.empty()) {
        c.icon(kArrow, x - 4, y - 14, 28, kDim);
        c.text(Font::Medium, 22, x + 30, y, crumb, kDim);
        y += 46;
    }
    c.text(Font::SemiBold, 42, x, y + 6, title, kText);
    y += 58;
}

void App::begin_scroll(float top, float bottom) {
    m_top = top;
    m_bottom = bottom;
    m_scroll += (m_scroll_to - m_scroll) * .22f;
    if (std::fabs(m_scroll - m_scroll_to) < .5f) m_scroll = m_scroll_to;
    const SDL_FRect box{0, top, Canvas::kWidth, bottom - top};
    c.clip(&box);
}

// What the player is on is kept in view with what belongs to it. The words and panels between two things that can be
// picked can't be reached by themselves: they come into view with the thing after them, those above the first one (the
// page's title) with the first, and those under the last with the last. All of it only as far as the thing itself, with
// a little around it, stays in view.
void App::keep_in_view(float height, float room) {
    if (m_dialog) return;
    if (m_zone == 0) { m_scroll_to = 0; return; }  // in the games' list: the page as it opens
    const std::string& id = m_focus[focus_key(1)];
    const Item* on = nullptr;
    for (const Item& i : m_items) if (i.zone == 1 && i.id == id) { on = &i; break; }
    if (!on) return;
    const auto place = [this](float at) { return at + m_scroll - m_top; };  // on the page, from its top
    const float top = place(on->at.y), foot = top + on->at.h;
    float from = 0, to = height;
    for (const Item& i : m_items) {
        if (i.zone != 1 || &i == on) continue;
        const float a = place(i.at.y), b = a + i.at.h;
        if (b <= top + 1) from = std::max(from, b);
        else if (a >= foot - 1) to = std::min(to, a);
    }
    // Under it only what is in its own panel, unless it is the last one: the next thing brings the rest.
    if (to < height) {
        to = foot + 40;
        for (const SDL_FRect& p : m_panels) if (place(p.y) <= top + 1 && place(p.y + p.h) >= foot - 1) to = std::max(to, place(p.y + p.h) + 20);
    }
    from = std::min(from, top - 40);
    to = std::max(to, foot + 40);
    if (to > m_scroll_to + room) m_scroll_to = to - room;
    if (from < m_scroll_to) m_scroll_to = from;
    // The thing itself comes first, its top before its foot.
    if (foot + 40 > m_scroll_to + room) m_scroll_to = foot + 40 - room;
    if (top - 40 < m_scroll_to) m_scroll_to = std::max(0.f, top - 40);
}

void App::end_scroll(float y) {
    c.clip(nullptr);
    const float height = y + m_scroll - m_top, room = m_bottom - m_top;
    keep_in_view(height, room);
    m_scroll_to = std::clamp(m_scroll_to, 0.f, std::max(0.f, height - room));
    if (height > room + 1) {
        const float bar = room * room / height;
        c.round(1898, m_top + 8 + m_scroll / height * (room - 16), 6, bar - 16, 3, Colour::hex(0xffffff, .2f));
        if (m_scroll < m_scroll_to || m_scroll < height - room - 2) c.gradient(kRailWidth, m_bottom - 40, Canvas::kWidth - kRailWidth, 40, kInk.alpha(0), kInk.alpha(.9f), true);
    }
    m_top = m_bottom = 0;
}

// ---- around the page

void App::header() {
    const Look l = look(here().game->id);
    c.glow(960, 0, 1200, 190, l.glow.alpha(.07f));
    // The first letter wears the picked game's colour (Header.svelte), which comes in softly: a jump from one colour to
    // another looked as if the logo itself had moved. Both parts are drawn in one box, the logo's own, on whole pixels.
    if (m_logo_game != here().game->id) {
        m_logo_from = m_logo_game.empty() ? l.glow : m_logo_ink;
        m_logo_start = m_now;
        m_logo_game = here().game->id;
    }
    const float come = std::clamp(float((m_now - m_logo_start) / .3), 0.f, 1.f);
    m_logo_ink = m_logo_from.mix(l.glow, come * come * (3 - 2 * come));
    const float h = 50, y = 27;
    c.fill({kLogoMark, std::end(kLogoMark)}, 56, y, h, m_logo_ink, kLogoIn);
    c.fill({kLogoName, std::end(kLogoName)}, 56, y, h, kText, kLogoIn);

    struct Tab { const char* name; const char* icon; Page page; };
    constexpr Tab tabs[3] = {{"Games", kLibrary, Page::Games}, {"Mods", kEdit, Page::Mods}, {"Settings", kGear, Page::Settings}};
    float w[3], all = 0;
    for (int i = 0; i < 3; i++) all += w[i] = c.width(Font::SemiBold, 25, tabs[i].name) + 94;
    float x = 960 - (all + 16) / 2;
    const auto shoulder = [&](float at, const char* t) { c.round(at, 34, 54, 36, 9, kControl); c.text(Font::SemiBold, 21, at + 27, 52, t, kSoft, Align::Centre); };
    shoulder(x - 78, "L1");
    const int open = m_page == Page::Games || m_page == Page::Fixes ? 0 : m_page == Page::Mods || m_page == Page::Enhanced ? 1 : 2;
    for (int i = 0; i < 3; i++) {
        const bool on = i == open;
        if (on) {
            c.round_gradient(x, 24, w[i], 56, 10, kBarTop, kBarBottom);
        }
        c.icon(tabs[i].icon, x + 24, 38, 28, on ? kBarInk : kSoft, 24, 2);
        c.text(Font::SemiBold, 25, x + 64, 52, tabs[i].name, on ? kBarInk : kBody);
        x += w[i] + 8;
    }
    shoulder(x + 16, "R1");
    if (m_update_known && !m_new.build.empty()) {
        const float cw = c.width(Font::SemiBold, 21, "Update available") + 72;
        c.round(kRight - cw, 30, cw, 44, 22, kAmber.alpha(.16f));
        c.icon(kDownload, kRight - cw + 16, 39, 26, kGold, 24, 2);
        c.text(Font::SemiBold, 21, kRight - 20, 52, "Update available", kGold, Align::Right);
    } else if (m_free) c.text(Font::Regular, 22, kRight, 52, size_text(m_free) + " free", kDim, Align::Right);
    c.rect(0, kHeader - 1, Canvas::kWidth, 1, kLine);
}

namespace {
constexpr const char* kCross = "M7.5 7.5l9 9M16.5 7.5l-9 9";
constexpr const char* kCircle = "M12 6.2a5.8 5.8 0 1 0 0 11.6 5.8 5.8 0 0 0 0-11.6z";
constexpr const char* kSquare = "M7 7h10v10H7z";
constexpr const char* kPad = "M9.5 3.5h5v6h6v5h-6v6h-5v-6h-6v-5h6z";
constexpr const char* kLines = "M7 9h10M7 12h10M7 15h10";
}  // namespace

void App::hints() {
    c.rect(0, kFoot, Canvas::kWidth, Canvas::kHeight - kFoot, kDeep);
    float x = 56;
    const float y = kFoot + 32;
    const auto hint = [&](const char* shape, Colour ink, const char* words) {
        if (shape == kPad) c.icon(shape, x, y - 18, 36, kSoft, 24, 1.8f);
        else if (shape == kLines) { c.round(x, y - 15, 44, 30, 15, kControlHi); c.icon(shape, x + 6, y - 16, 32, kText, 24, 1.8f); x += 8; }
        else { c.round(x, y - 18, 36, 36, 18, kControlHi); c.icon(shape, x + 2, y - 16, 32, ink, 24, 2.1f); }
        x += 48;
        x += c.text(Font::Medium, 22, x, y, words, kSoft) + 40;
    };
    const Item* i = focused();
    hint(kPad, kSoft, i && i->turn ? "Choose, change" : "Choose");
    const bool list = m_zone == 0 && !m_dialog;
    if (list) hint(kCross, Colour::hex(0x9db7ff), "Open");
    else if (i && i->ok) hint(kCross, Colour::hex(0x9db7ff), i->turn ? "Next" : "Select");
    if (i && i->square) hint(kSquare, Colour::hex(0xf3a6d8), "On or off");
    if (m_dialog || !list) hint(kCircle, Colour::hex(0xff9a8f), m_dialog ? "Close" : "Back");
    if (!m_dialog && (m_page == Page::Games || m_page == Page::Mods)) hint(kLines, kText, "More");
    // A job goes on whatever page is open.
    const JobView j = m_jobs.view();
    if (j.state == JobView::State::Running) {
        std::string t = j.title + ": " + (j.note.empty() ? j.phase : j.note);
        const float w = c.width(Font::Medium, 22, t);
        c.text(Font::Medium, 22, kRight, y, t, kAmber, Align::Right, 760);
        const float at = kRight - std::min(w, 760.f) - 30, a = float(std::fmod(m_now * 1.6, 1.0)) * 6.2832f;
        for (int k = 0; k < 8; k++) { const float b = a + float(k) * .785f; c.round(at + std::cos(b) * 10 - 2, y + std::sin(b) * 10 - 2, 5, 5, 2.5f, kAmber.alpha(.15f + .1f * float(k))); }
    }
}

// SideList.svelte's disc: under the pointer it rolls a little to the right and stands out; the open one is larger and turned
// back a little. Here the list's focus is the pointer. A move starts from wherever the last one had come to.
App::DiscPose App::pose(std::size_t n, bool picked) {
    constexpr DiscPose rest{0, 1, 0, .85f}, under{10, 1.1f, 4, 1}, open{-8, 1.1f, 0, 1};
    if (m_discs.size() <= n) m_discs.resize(n + 1, {rest, rest, -10, -1});
    DiscMove& d = m_discs[n];
    // cubic-bezier(.34, 1.45, .64, 1) over half a second: a little past the mark, then back.
    const auto now = [&] {
        const float x = std::clamp(float((m_now - d.start) / .5), 0.f, 1.f);
        float t = x;
        for (int i = 0; i < 6; i++) {
            const float u = 1 - t, at = 3 * u * u * t * .34f + 3 * u * t * t * .64f + t * t * t, slope = 3 * u * u * .34f + 6 * u * t * .3f + 3 * t * t * .36f;
            t = std::clamp(t - (at - x) / std::max(slope, .05f), 0.f, 1.f);
        }
        const float u = 1 - t, k = x >= 1 ? 1 : 3 * u * u * t * 1.45f + 3 * u * t * t + t * t * t;
        const auto mix = [k](float a, float b) { return a + (b - a) * k; };
        return DiscPose{mix(d.from.turn, d.to.turn), mix(d.from.size, d.to.size), mix(d.from.right, d.to.right), std::clamp(mix(d.from.shown, d.to.shown), 0.f, 1.f)};
    };
    const int want = !picked ? 0 : zone() == 0 ? 1 : 2;
    if (want != d.want) {
        const DiscPose at = now();
        const bool first = d.want < 0;  // the list as it opens stands still
        d.to = want == 0 ? rest : want == 1 ? under : open;
        d.from = first ? d.to : at;
        d.start = m_now;
        d.want = want;
    }
    return now();
}

void App::rail() {
    c.rect(0, kHeader, kRailWidth, kFoot - kHeader, kRail);
    const float h = 146, top = kHeader + (kFoot - kHeader - h * float(m_states.size())) / 2;
    for (std::size_t n = 0; n < m_states.size(); n++) {
        const GameState& s = m_states[n];
        const float y = top + float(n) * h;
        const std::string id = "g" + std::to_string(n);
        const SDL_FRect at{20, y + 5, kRailWidth - 40, h - 10};
        const bool picked = int(n) == m_game;
        m_focus["list"] = "g" + std::to_string(m_game);
        item(id, at, [] {});
        if (picked) c.round(at.x, at.y, at.w, at.h, 12, kRail.mix(kAmber, .12f));
        // OpenRAC's own icon for each game: the mark on black under the game's light (src-tauri/steam/games).
        const float side = 96, ix = at.x + 18, iy = y + (h - side) / 2;
        const bool later = s.kind == GameState::Kind::Unavailable || (s.planned && !s.set_up.there);
        // The print of the game's own disc, as in OpenRAC's launcher; without art, its icon for the game.
        const DiscPose p = pose(n, picked);
        const float across = (side + 14) * p.size;
        const bool print = c.picture(disc_print(*s.v), ix + side / 2 - across / 2 + p.right, iy + side / 2 - across / 2, across, across, later ? std::min(.6f, p.shown) : p.shown, .5f, p.turn);
        if (!print) {
        c.round(ix, iy, side, side, 22, Colour::hex(0x1c1b1b));
        const SDL_FRect in{ix, iy, side, side};
        c.clip(&in);
        c.glow(ix + side / 2, iy, side * .7f, side * .55f, look(s.game->id).glow.alpha(.75f));
        c.clip(nullptr);
        c.corners(ix, iy, side, side, 22, picked ? kRail.mix(kAmber, .12f) : kRail);
        mark(ix + 19, iy + 22, 52, later ? kAmber.alpha(.55f) : kAmber);
        }
        const float tx = ix + side + 22, room = at.x + at.w - tx - 12;
        const auto lines = c.wrap(Font::SemiBold, 25, short_title(s.game->title), room);
        const bool two = lines.size() > 1;
        for (std::size_t i = 0; i < lines.size() && i < 2; i++) c.text(Font::SemiBold, 25, tx, y + h / 2 + (two ? -32 : -17) + float(i) * 31, lines[i], picked ? kGold : kText, Align::Left, room);
        const Colour tone = s.tone == GameState::Tone::Ok ? kOk : s.tone == GameState::Tone::Warn ? kAmber : kDim;
        const float sy = y + h / 2 + (two ? 32 : 20);
        c.round(tx, sy - 5, 10, 10, 5, tone);
        c.text(Font::Regular, 21, tx + 20, sy, s.status, kSoft, Align::Left, room - 20);
        focus_ring(id, at, 12);
    }
}

float App::job_strip(float x, float y, float w, const JobView& j) {
    const Strings tail = m_details ? Strings(j.lines.end() - std::ptrdiff_t(std::min<std::size_t>(8, j.lines.size())), j.lines.end()) : Strings{};
    const float h = 148 + (m_details ? 8 * 29 + 24 : 0);
    panel(x, y, w, h);
    std::string phase = j.phase;
    if (j.steps > 1) phase += "  (" + std::to_string(j.step) + " of " + std::to_string(j.steps) + ")";
    c.text(Font::SemiBold, 26, x + 30, y + 38, phase, kText);
    c.text(Font::Medium, 24, x + w - 30, y + 38, j.note, kGold, Align::Right);
    const float bx = x + 30, bw = w - 60, by = y + 68;
    c.round(bx, by, bw, 12, 6, kDeep);
    if (j.percent >= 0) c.round(bx, by, std::max(12.f, bw * float(j.percent) / 100), 12, 6, kAmber);
    else {  // no count: a light that goes to and fro
        const float t = float(std::fmod(m_now / 2.2, 1.0)), s = .5f - .5f * std::cos(t * 6.2832f);
        c.round(bx + (bw - 260) * s, by, 260, 12, 6, kAmber.alpha(.85f));
    }
    const std::string time = elapsed_text(j.seconds) + (j.left.empty() ? "" : " \xc2\xb7 " + j.left);
    c.text(Font::Regular, 22, x + 30, y + 113, time, kSoft);
    const std::string last = j.lines.empty() ? "" : j.lines.back();
    const float from = c.width(Font::Regular, 22, time) + 60;
    if (!m_details) c.text(Font::Regular, 20, x + 30 + from, y + 113, last.substr(last.find_first_not_of(' ') == std::string::npos ? 0 : last.find_first_not_of(' ')), kDim, Align::Left, w - from - 260);
    const float dw = c.width(Font::Medium, 21, "Details") + 60;
    const SDL_FRect d{x + w - 30 - dw, y + 92, dw, 42};
    const SDL_FRect strip{x, y, w, h};  // the whole strip, so Down finds it from anywhere above
    const bool on = item("details", strip, [this] { m_details = !m_details; });
    c.round(d.x, d.y, d.w, d.h, 8, on ? kControlHi : kControl);
    c.text(Font::Medium, 21, d.x + 18, d.y + 21, "Details", kText);
    c.icon(m_details ? "M6 15l6-6 6 6" : "M6 9l6 6 6-6", d.x + d.w - 36, d.y + 10, 22, kSoft);
    focus_ring("details", strip, 12);
    if (m_details) {
        c.round(x + 30, y + 148, w - 60, 8 * 29 + 4, 8, kDeep);
        if (tail.empty()) c.text(Font::Regular, 19, x + 48, y + 172, "Nothing has been printed yet.", kDim);
        for (std::size_t i = 0; i < tail.size(); i++) c.text(Font::Regular, 19, x + 48, y + 166 + float(i) * 29, tail[i], kSoft, Align::Left, w - 96);
    }
    return h;
}

// ---- pages

void App::games_page() {
    GameState& s = here();
    const Version& v = *s.v;
    const Look l = look(s.game->id);
    const JobView j = m_jobs.view();
    const bool mine = j.state != JobView::State::None && j.version == v.key;
    begin_scroll(kHeader, kFoot);
    float y = kHeader + 40 - m_scroll;

    if (const Action* a = v.action("play"); a && !a->warning.empty() && !s.planned) y += notice(kLeft, y, kWide, a->warning, false) + 28;
    if (!s.crash.empty() && !s.planned) {       // CrashNotice.svelte
        std::string when;       // 12/27/2026 at 9:18 PM
        if (int year, month, day, hour, minute; std::sscanf(s.crash.c_str(), "crash-%4d-%2d-%2d_%2d-%2d", &year, &month, &day, &hour, &minute) == 5) {
            char t[80];
            std::snprintf(t, sizeof t, "%d/%d/%d at %d:%02d %s", month, day, year, hour % 12 ? hour % 12 : 12, minute, hour < 12 ? "AM" : "PM");
            when = t;
        }
        const float x = kRight - 26 - c.width(Font::SemiBold, 60 * .37f, "Dismiss") - 60 * .88f, top = y;
        const float h = notice(kLeft, y, kWide, "The game crashed" + (when.empty() ? "" : " on " + when) + ". This is a problem in OpenRAC or its PS5 port, not something you did, and your saves are kept. The report helps to fix it: "
            + m_library.paths().game_data(s.game->id) + "/crashes/" + s.crash, true, kRight - x + 20);
        button("crash", x, top + (h - 60) / 2, "Dismiss", nullptr, [this] {
            const GameState& now = here();
            const std::string path = m_library.paths().data + "/launcher/launcher.ini";
            std::string error;
            if (!files::write_whole(path, ini::with_value(files::read(path).value_or(""), "crash_seen_" + now.game->id, now.crash), error)) toast(error, true);
            m_focus[focus_key(1)] = "main";
            refresh();
        }, 0);
        y += h + 28;
    }
    if (mine && j.state == JobView::State::Failed) {
        y += notice(kLeft, y, kWide, (j.kind == "bake" ? "The lighting could not be prepared. " : "Setup did not finish. ") + (j.error.empty() ? "" : std::string(1, char(std::toupper((unsigned char)j.error[0]))) + j.error.substr(1)), true) + 28;
    }

    // The band: the game's name and what to do next.
    const float hero = 388;
    const SDL_FRect band{kLeft, std::max(y, kHeader), kWide, std::max(0.f, std::min(y + hero, kFoot) - std::max(y, kHeader))};
    c.round_gradient(kLeft, y, kWide, hero, 12, l.from.mix(l.to, .06f), l.to);
    bool art = false;
    if (band.h > 24) {
        const SDL_FRect in{kLeft, band.y, kWide, band.h};
        c.clip(&in);
        art = c.picture(s.game->id, kLeft, y, kWide, hero);
        if (art) {      // dark where the words are, and at the foot
            c.gradient(kLeft, y, kWide * .7f, hero, kInk.alpha(.86f), kInk.alpha(0), false);
            c.gradient(kLeft, y + hero * .4f, kWide, hero * .6f, kInk.alpha(0), kInk.alpha(.8f), true);
        } else {
            c.glow(kLeft + kWide * .72f, y, kWide * .55f, hero * .8f, l.from.mix(Colour::hex(0xffffff), .12f).alpha(.5f));
            mark(kRight - 640, y - 26, 470, Colour::hex(0xffffff, .05f));
        }
        const SDL_FRect page{0, kHeader, Canvas::kWidth, kFoot - kHeader};
        c.clip(&page);
        c.corners(kLeft, y, kWide, hero, 12, kInk);
    }
    const auto [series, name] = title_lines(s.game->title);
    const float big = 50;
    const float tw = std::max({c.width(Font::SemiBold, big, series), c.width(Font::SemiBold, big, name), 420.f}) + 76, th = name.empty() ? 140.f : 194.f;
    const float ty = y + (name.empty() ? 40 : 30);
    if (art) {
        c.text(Font::SemiBold, 23, kLeft + 42, ty + 18, std::to_string(s.game->year) + "   \xc2\xb7   " + region_label(v.name), kAmber);
        c.text(Font::Name, 56, kLeft + 40, ty + 76, series, kText);
        if (!name.empty()) c.text(Font::Name, 56, kLeft + 40, ty + 144, name, kText);
    } else {
    c.round(kLeft + 40, ty, tw, th, 10, kPanel.alpha(.92f));
    c.text(Font::SemiBold, big, kLeft + 78, ty + 50, series, kGold);
    if (!name.empty()) c.text(Font::SemiBold, big, kLeft + 78, ty + 110, name, kGold);
    c.text(Font::Medium, 23, kLeft + 78, ty + th - 34, region_label(v.name) + "   \xc2\xb7   " + std::to_string(s.game->year) + "   \xc2\xb7   " + v.serial, kAmber);
    }

    const float bx = kLeft + 40, by = y + hero - 40 - 96;
    const float bw = button("main", bx, by, s.label, s.icon, [this] { main_action(); }, s.disabled ? 3 : s.primary ? 1 : 0, 96, 330);
    float after = bx + bw + 18;
    const SDL_FRect m{after, by, 96, 96};
    const bool on = item("more", m, [this] { more(); });
    c.round(m.x, m.y, m.w, m.h, 10, on ? kControlHi : kDeep.alpha(.75f));
    c.icon(kMore, m.x + 26, m.y + 26, 44, kText, 24, 2);
    focus_ring("more", m, 10);
    after += 96 + 34;
    if (!s.hint.empty() && s.kind != GameState::Kind::Working) {
        const float room = kRight - 40 - after;
        const auto lines = c.wrap(Font::Regular, 23, s.hint, room);
        const float step = 31, from = by + 48 - float(lines.size() - 1) * step / 2;
        for (std::size_t i = 0; i < lines.size(); i++) c.text(Font::Regular, 23, after, from + float(i) * step, lines[i], kText);
    }
    y += hero + 28;

    if (mine && j.state == JobView::State::Running) y += job_strip(kLeft, y, kWide, j) + 28;

    // What is left to do.
    if (s.kind != GameState::Kind::Play && !(s.planned && !s.set_up.there)) {
        float x = kLeft + 4;
        const auto step = [&](const char* text, bool done) {
            c.round(x, y + 8, 28, 28, 14, done ? kOk : kPanelHi);
            if (done) c.icon(kCheck, x + 4, y + 12, 20, kDeep, 24, 3);
            x += 40 + c.text(Font::Medium, 22, x + 40, y + 22, text, done ? kOk : kSoft) + 36;
        };
        step("Setup done", s.set_up.there);
        if (!s.planned && s.program) step("Levels ready", s.set_up.there && s.levels_ready);
        y += 44 + 28;
    }

    if (!s.set_up.there && !(mine && j.state == JobView::State::Running)) {
        const float h = 176;
        panel(kLeft, y, kWide, h);
        c.icon(kFolder, kLeft + 30, y + 26, 34, kAmber);
        c.text(Font::SemiBold, 26, kLeft + 80, y + 43, "Your disc", kText);
        int known = 0;
        for (const Image& i : m_found) known += !i.key.empty() && !i.part;
        chip(kRight - 30, y + 43, m_images.looking() ? "Looking\xe2\x80\xa6" : m_found.empty() ? "No images found" : plural(int(m_found.size()), "image", "images") + " found, " + std::to_string(known) + " known", known ? kOk : kSoft, Align::Right);
        c.text(Font::Regular, 23, kLeft + 30, y + 95, "Folder for disc images (.iso):", kSoft);
        c.text(Font::Medium, 23, kLeft + 30 + c.width(Font::Regular, 23, "Folder for disc images (.iso): ") + 6, y + 95, m_library.paths().images(), kGold);
        std::string room = "Setup needs about " + size_text(s.needs) + ".";
        if (m_free) room += " " + size_text(m_free) + " is free.";
        c.text(Font::Regular, 23, kLeft + 30, y + 136, room, m_free && m_free < s.needs ? kErr : kSoft);
        y += h + 28;
    }

    if (s.planned) {
        const std::string text = "OpenRAC is rebuilding " + s.game->title + " so it runs natively. Play appears here when it is ready" + (s.set_up.there ? "; your setup is already done." : ". You can run Setup now, so it is ready too.");
        const auto lines = c.wrap(Font::Regular, 24, text, kWide - 60);
        const float h = 90 + float(lines.size()) * 34 + (v.percent >= 0 ? 88 : 10);
        panel(kLeft, y, kWide, h);
        c.text(Font::SemiBold, 28, kLeft + 30, y + 44, "Not playable yet", kText);
        for (std::size_t i = 0; i < lines.size(); i++) c.text(Font::Regular, 24, kLeft + 30, y + 92 + float(i) * 34, lines[i], kBody);
        if (v.percent >= 0) {
            const float py = y + h - 74;
            c.text(Font::Medium, 22, kLeft + 30, py, "Code rebuilt so far", kSoft);
            c.text(Font::SemiBold, 22, kRight - 30, py, percent_text(v.percent), kGold, Align::Right);
            c.round(kLeft + 30, py + 26, kWide - 60, 12, 6, kDeep);
            c.round(kLeft + 30, py + 26, std::max(12.f, (kWide - 60) * float(v.percent) / 100), 12, 6, kAmber);
        }
        y += h + 28;
    }

    if (!m_fixes.empty() && !s.planned) {
        int on_now = 0, fixes = 0, others = 0;
        for (const DifferenceGroup& g : m_fixes) for (const Difference& d : g.entries) if (d.kind == "fix") { fixes++; on_now += d.on; } else others++;
        std::string sum = on_now < fixes ? std::to_string(on_now) + " of " + plural(fixes, "game fix", "game fixes") + " on" : plural(fixes, "game fix", "game fixes") + " on";
        if (others) sum += " \xc2\xb7 " + plural(others, "more change", "more changes");
        const SDL_FRect at{kLeft, y, kWide, 104};
        const bool lit = item("fixes", at, [this] { go(Page::Fixes); });
        panel(at.x, at.y, at.w, at.h, lit);
        c.text(Font::SemiBold, 26, kLeft + 30, y + 36, "Fixes and changes", kText);
        c.text(Font::Regular, 22, kLeft + 30, y + 72, sum, kSoft);
        c.icon(kNext, kRight - 60, y + 36, 32, kSoft);
        focus_ring("fixes", at, 12);
        y += 104 + 28;
    }
    end_scroll(y + 12);
}

void App::mods_page() {
    const GameState& s = here();
    const Version& v = *s.v;
    begin_scroll(kHeader, kFoot);
    float y = kHeader + 60 - m_scroll;
    head(kLeft, y, "Mods", "");
    c.text(Font::Regular, 24, kLeft, y - 6, s.game->title + ", " + region_label(v.name), kSoft);
    y += 48;
    if (!enhanced::supported(v) && (s.planned || !texture_packs::supported(v))) {
        y += notice(kLeft, y, kWide, s.planned ? "Mods come with the game's port: " + s.game->title + " is not playable yet." : "There are no mods for this disc yet.", false) + 28;
    }
    if (!s.planned && texture_packs::supported(v)) {
        const float h = 128;
        const SDL_FRect at{kLeft, y, kWide, h};
        const bool lit = item("packs", at, [this] { texture_pack_list(); });
        panel(at.x, at.y, at.w, at.h, lit);
        c.text(Font::SemiBold, 28, kLeft + 30, y + 42, "Texture pack", kText);
        const JobView j = m_jobs.view();
        const bool working = j.state == JobView::State::Running && j.kind == "pack" && j.version == v.key;
        const bool failed = j.state == JobView::State::Failed && j.kind == "pack" && j.version == v.key;
        c.text(Font::Regular, 23, kLeft + 30, y + 88, working ? j.phase + (j.note.empty() ? "" : ", " + j.note) : failed ? "It could not be installed: " + j.error : m_pack.empty() ? "Off. Sharper pictures from packs made for PCSX2." : m_pack, failed ? kAmber : kBody);
        c.icon(kNext, kRight - 62, y + h / 2 - 16, 32, kSoft);
        focus_ring("packs", at, 12);
        y += h + 28;
    }
    if (enhanced::supported(v)) {
        const bool on = enhanced::on(m_settings);
        const auto lines = c.wrap(Font::Regular, 23, "Improved lighting and effects whilst preserving the charm of the original visuals we all love.", kWide - 60 - 190);
        const float h = 128 + float(lines.size()) * 32;
        const SDL_FRect at{kLeft, y, kWide, h};
        const bool lit = item("enhanced", at, [this] { go(Page::Enhanced); }, [this, on] { set_enhanced(!on); });
        panel(at.x, at.y, at.w, at.h, lit);
        const float w = c.text(Font::SemiBold, 28, kLeft + 30, y + 42, "Enhanced graphics", kText);
        chip(kLeft + 30 + w + 20, y + 42, "Experimental", kAmber);
        for (std::size_t i = 0; i < lines.size(); i++) c.text(Font::Regular, 23, kLeft + 30, y + 88 + float(i) * 32, lines[i], kBody);
        const JobView j = m_jobs.view();
        std::string light = j.state == JobView::State::Running && j.kind == "bake" && j.version == v.key ? "Preparing the lighting" + (j.note.empty() ? std::string() : ", " + j.note)
                            : !m_bake.levels ? "The levels are not ready yet" : m_bake.ready >= m_bake.levels ? "Lighting ready" : m_bake.ready ? "Lighting ready for " + std::to_string(m_bake.ready) + " of " + std::to_string(m_bake.levels) + " levels" : "Lighting not prepared";
        c.text(Font::Medium, 21, kLeft + 30, y + h - 34, light, kDim);
        toggle(kRight - 160, y + h / 2, on);
        c.icon(kNext, kRight - 62, y + h / 2 - 16, 32, kSoft);
        focus_ring("enhanced", at, 12);
        y += h + 28;
    }
    end_scroll(y + 12);
}

void App::enhanced_page() {
    const Version& v = *here().v;
    const float x = 260, w = 1400;
    const bool on = enhanced::on(m_settings);
    begin_scroll(kHeader, kFoot);
    float y = kHeader + 52 - m_scroll;
    head(x, y, "Enhanced graphics", "Mods, " + here().game->title);
    y += c.paragraph(Font::Regular, 23, x, y,
                     "Sharp sun shadows and Ratchet's own, soft shade in corners and, with the lighting prepared, light that bounces off the world, drawn by the game itself. Classic keeps the game's own light and is ready at once. "
                     "Balanced and Cinematic add the bounced light, prepared on this PS5 from your own levels: once, and again after they are read from your disc again.", kBody, w, 33) + 14;

    {
        const SDL_FRect at{x, y, w, 84};
        const bool lit = item("switch", at, [this, on] { set_enhanced(!on); }, [this, on] { set_enhanced(!on); });
        panel(at.x, at.y, at.w, at.h, lit);
        c.text(Font::SemiBold, 26, x + 30, y + 42, on ? "On" : "Off", on ? kGold : kText);
        if (!on) c.text(Font::Regular, 22, x + 110, y + 42, "Its settings are kept for when you switch it on.", kSoft);
        toggle(x + w - 100, y + 42, on);
        focus_ring("switch", at, 12);
        y += 84 + 24;
    }

    const JobView j = m_jobs.view();
    const bool baking = j.state == JobView::State::Running && j.kind == "bake" && j.version == v.key;
    if (j.state == JobView::State::Failed && j.kind == "bake" && j.version == v.key) y += notice(x, y, w, "The lighting could not be prepared. " + j.error, true) + 24;
    if (baking) {
        y += job_strip(x, y, w, j) + 16;
        y += 0;
        button("stop", x, y, "Stop", kX, [this] { m_jobs.stop(); }, 0);
        y += 60 + 28;
    } else {
        std::string text = !m_baker ? "This copy of the game has no lighting baker." : !m_bake.levels ? "Get the levels ready on the game's page first."
                           : m_bake.ready >= m_bake.levels ? "Ready for all " + std::to_string(m_bake.levels) + " levels." : "Ready for " + std::to_string(m_bake.ready) + " of " + std::to_string(m_bake.levels) + " levels.";
        if (m_bake.levels && m_bake.partial) text += " " + (m_bake.partial == 1 ? std::string("1 level was") : std::to_string(m_bake.partial) + " levels were") + " stopped part way: preparing goes on from there.";
        if (m_bake.levels && m_bake.failed) text += " " + (m_bake.failed == 1 ? std::string("1 level") : std::to_string(m_bake.failed) + " levels") + " could not be prepared.";
        const bool some = m_bake.ready + m_bake.partial + m_bake.failed > 0, all = m_bake.levels && m_bake.ready >= m_bake.levels;
        const bool buttons = m_bake.available || some;
        const auto lines = c.wrap(Font::Regular, 23, text, w - 60);
        const std::string fallback = all ? "" : "A level without it keeps the game's own light: Balanced, Cinematic and bounced light wait for it.";
        const float h = 78 + float(lines.size()) * 32 + (all ? 0 : 34) + (buttons ? 88 : 12);
        panel(x, y, w, h);
        c.text(Font::SemiBold, 26, x + 30, y + 40, "Lighting", kText);
        for (std::size_t i = 0; i < lines.size(); i++) c.text(Font::Regular, 23, x + 30, y + 84 + float(i) * 32, lines[i], all ? kOk : kBody);
        if (!all) c.text(Font::Regular, 21, x + 30, y + 84 + float(lines.size()) * 32, fallback, kDim);
        float bx = x + 30;
        const float by = y + h - 60 - 24;
        if (m_bake.available) bx += button("bake", bx, by, all ? "Prepare again" : m_bake.partial ? "Go on preparing" : "Prepare lighting", kRefresh, [this] { prepare_lighting(); }, all ? 0 : 1) + 16;
        if (some) button("unbake", bx, by, "Delete the lighting", kTrash, [this] {
            const int n = m_bake.ready + m_bake.partial + m_bake.failed;
            ask("Delete the lighting", std::string("Delete the prepared lighting of ") + (n == 1 ? "this level" : "these " + std::to_string(n) + " levels") + "? The game keeps its original lighting until you prepare it again, which takes a while.",
                {{"Delete", [this] { std::string error; if (enhanced::delete_bakes(m_library, *here().v, error)) toast("The prepared lighting is deleted."); else toast(error, true); read_page(); }, false, true}, {"Cancel", [] {}, true}});
        }, 2);
        y += h + 28;
    }

    c.text(Font::SemiBold, 28, x, y + 14, "Settings", kText);
    c.text(Font::Regular, 21, x + w, y + 14, "Saves as you go", kDim, Align::Right);
    y += 50;
    bool advanced = false;
    for (const Setting& s : enhanced::settings()) {
        if (s.advanced && !advanced) { advanced = true; y += 16; c.text(Font::SemiBold, 24, x, y + 14, "Advanced", kSoft); y += 46; }
        const std::string now = enhanced::read(m_settings, s), id = "s:" + s.key;
        const bool here_now = m_focus[focus_key(1)] == id && m_zone == 1;
        const auto lines = here_now && !s.description.empty() ? c.wrap(Font::Regular, 21, s.description, w - 60) : Strings{};
        const float h = 76 + float(lines.size()) * 30 + (lines.empty() ? 0 : 10);
        const SDL_FRect at{x, y, w, h};
        const bool lit = item(id, at, [this, &s] { change(s, 1); }, {}, [this, &s](int by) { change(s, by); });
        panel(at.x, at.y, at.w, at.h, lit);
        c.text(Font::Medium, 25, x + 30, y + 38, s.name, on ? kText : kSoft);
        if (s.kind == "bool") toggle(x + w - 100, y + 38, now == "1");
        else if (s.kind == "float") {
            const float t = float((std::strtod(now.c_str(), nullptr) - s.min) / (s.max - s.min));
            const float bx = x + w - 470, bw = 360;
            c.round(bx, y + 33, bw, 10, 5, kDeep);
            c.round(bx, y + 33, std::max(10.f, bw * t), 10, 5, kAmber);
            c.round(bx + bw * t - 12, y + 26, 24, 24, 12, lit ? kGold : kAmber);
            c.text(Font::Medium, 23, x + w - 30, y + 38, now, kText, Align::Right);
        } else {
            float bx = x + w - 24;
            for (std::size_t i = s.choices.size(); i-- > 0;) {  // values on one strip, the picked one in the gold tint
                const float cw = c.width(Font::Medium, 22, s.choices[i].name) + 32;
                bx -= cw;
                const bool is = s.choices[i].value == now;
                c.rect(bx, y + 16, cw, 44, is ? kOn : kDeep);
                c.text(Font::Medium, 22, bx + cw / 2, y + 38, s.choices[i].name, is ? kGold : kSoft, Align::Centre);
            }
        }
        for (std::size_t i = 0; i < lines.size(); i++) c.text(Font::Regular, 21, x + 30, y + 84 + float(i) * 30, lines[i], kSoft);
        focus_ring(id, at, 12);
        y += h + 10;
    }
    y += 16;
    button("reset", x, y, "Reset to defaults", "M4.5 12a7.5 7.5 0 1 0 2.2-5.3L4.5 9M4.5 4.5V9H9", [this] {
        ask("Reset to defaults", "Put every setting of Enhanced graphics back to its default?", {{"Reset", [this] {
            std::string error;
            for (const Setting& s : enhanced::settings()) if (!enhanced::set(m_library.paths(), *here().v, s.key, s.normal, error)) { toast(error, true); break; }
            if (error.empty()) toast("Every setting is back to its default.");
            m_settings = text_of_settings();
        }, true}, {"Cancel", [] {}}});
    }, 0);
    y += 60 + 28;
    end_scroll(y + 12);
}

void App::fixes_page() {
    const float x = 260, w = 1400;
    begin_scroll(kHeader, kFoot);
    float y = kHeader + 52 - m_scroll;
    head(x, y, "Fixes and changes", here().game->title);
    y += c.paragraph(Font::Regular, 23, x, y, "What this version does otherwise than the PlayStation 2 game, and why. A fix that is on is the port's; off plays as on a PlayStation 2.", kBody, w, 33) + 18;
    for (const DifferenceGroup& g : m_fixes) {
        c.text(Font::SemiBold, 28, x, y + 16, g.title, kText);
        c.text(Font::Regular, 22, x + w, y + 16, g.summary(), kDim, Align::Right);
        y += 44;
        y += c.paragraph(Font::Regular, 21, x, y + 8, g.about, kSoft, w, 30) + 14;
        for (const Difference& d : g.entries) {
            const std::string id = "f:" + d.id;
            const bool open = m_focus[focus_key(1)] == id && m_zone == 1;
            const float room = w - 60;
            const auto original = open ? c.wrap(Font::Regular, 21, "Original: " + d.original, room) : Strings{}, port = open ? c.wrap(Font::Regular, 21, "Port: " + d.port, room) : Strings{};
            const float h = 74 + (open ? float(original.size() + port.size()) * 30 + 26 : 0);
            const SDL_FRect at{x, y, w, h};
            std::function<void()> flip;
            if (d.kind == "fix") flip = [this, key = d.key, on = d.on] {
                std::string error;
                if (!set_fix(m_library.paths(), *here().v, key, !on, error)) toast(error, true);
                read_page();
            };
            const bool lit = item(id, at, flip, flip);
            panel(at.x, at.y, at.w, at.h, lit);
            c.text(Font::Medium, 25, x + 30, y + 37, d.name, kText, Align::Left, w - 260);
            if (d.kind == "fix") toggle(x + w - 100, y + 37, d.on);
            else if (d.kind == "always" || d.kind == "guard") c.text(Font::Medium, 21, x + w - 30, y + 37, "Always on", kDim, Align::Right);
            float ty = y + 84;
            for (const std::string& t : original) { c.text(Font::Regular, 21, x + 30, ty, t, kSoft); ty += 30; }
            ty += 10;
            for (const std::string& t : port) { c.text(Font::Regular, 21, x + 30, ty, t, kBody); ty += 30; }
            focus_ring(id, at, 12);
            y += h + 10;
        }
        y += 24;
    }
    end_scroll(y + 12);
}

void App::settings_page() {
    const float x = 260, w = 1400;
    begin_scroll(kHeader, kFoot);
    float y = kHeader + 60 - m_scroll;
    head(x, y, "Settings", "");
    y += 6;
    {
        const JobView j = m_jobs.view();
        const bool runs = j.kind == "update" && j.state == JobView::State::Running;
        const bool any = !m_new.build.empty();
        if (j.kind == "update" && j.state == JobView::State::Failed) y += notice(x, y, w, "The update did not finish. " + (j.error.empty() ? "" : std::string(1, char(std::toupper((unsigned char)j.error[0]))) + j.error.substr(1)), true) + 24;
        if (runs) {
            y += job_strip(x, y, w, j) + 16;
            if (!j.final) { button("stop", x, y, "Stop", kX, [this] { m_jobs.stop(); }, 0, 58); y += 58; }
            y += 28;
        } else {
            const float h = 236;
            panel(x, y, w, h);
            c.icon(kDownload, x + 30, y + 24, 34, kAmber);
            c.text(Font::SemiBold, 27, x + 80, y + 41, "Updates", kText);
            const auto day = [](const std::string& iso) { int a, b, d; char t[40] = {}; if (std::sscanf(iso.c_str(), "%d-%d-%d", &a, &b, &d) == 3) std::snprintf(t, sizeof t, " \xc2\xb7 %d/%d/%d", b, d, a); return std::string(t); };
            c.text(Font::Regular, 22, x + w - 30, y + 41, m_here.build.empty() ? "" : "Build " + m_here.build + " \xc2\xb7 OpenRAC " + m_here.openrac + day(m_here.date), kSoft, Align::Right);
            const std::string said = m_replaced ? "The update is in place. Close OpenRAC and open it again." : m_checking ? "Checking\xe2\x80\xa6" : any ? "Build " + m_new.build + " is available" + day(m_new.date) + ", with OpenRAC " + m_new.openrac + "."
                : !m_update_error.empty() ? "The last check did not work: " + m_update_error : m_update_known ? "This is the newest version." : "Not checked yet.";
            c.text(Font::Regular, 23, x + 30, y + 92, said, any ? kGold : kBody, Align::Left, w - 60);
            c.text(Font::Regular, 21, x + 30, y + 128, m_channel == "latest" ? "Latest: every new build, with the newest OpenRAC. It may have new problems." : m_channel == "off" ? "Off: nothing is checked until you ask." : "Stable: only builds that were played and found good.", kDim);
            float bx = x + 30;
            if (any && !m_replaced) bx += button("update", bx, y + h - 82, "Update to build " + m_new.build, kDownload, [this] { get_update(); }, 1, 58) + 16;
            bx += button("check", bx, y + h - 82, "Check now", kRefresh, [this] { look_for_update(true); }, m_replaced ? 3 : m_checking ? 4 : 0, 58) + 16;
            button("channel", bx, y + h - 82, std::string("Get: ") + (m_channel == "latest" ? "Latest" : m_channel == "off" ? "Off" : "Stable"), kGear, [this] {
                std::string error;
                const std::string to = m_channel == "stable" ? "latest" : m_channel == "latest" ? "off" : "stable";
                if (!update::set_channel(m_library.paths(), to, error)) { toast(error, true); return; }
                m_channel = to;
                m_new = {};
                m_update_known = false;
                m_update_error.clear();
                if (to != "off") look_for_update(false);
            }, m_checking ? 4 : 0, 58);
            y += h + 28;
        }
    }
    {
        const float h = 200;
        if (m_now - m_art_looked > 1) { m_art_looked = m_now; m_art_all = art::complete(m_library.paths()); }
        const bool all = m_art_all;
        panel(x, y, w, h);
        c.icon(kDownload, x + 30, y + 24, 34, kAmber);
        c.text(Font::SemiBold, 27, x + 80, y + 41, "Artwork", kText);
        c.text(Font::Regular, 22, x + w - 30, y + 41, all ? "All there" : m_art_busy ? "Getting it\xe2\x80\xa6" : "Not all there", all ? kOk : kSoft, Align::Right);
        c.text(Font::Regular, 23, x + 30, y + 88, "The games\xe2\x80\x99 pictures come from SteamGridDB and the LaunchBox Games Database. They are Sony\xe2\x80\x99s and the studios\xe2\x80\x99.", kBody, Align::Left, w - 60);
        float bx = x + 30;
        bx += button("art", bx, y + h - 82, std::string("Get it by itself: ") + (m_art_wanted ? "On" : "Off"), kGear, [this] {
            std::string error;
            if (!art::set_wanted(m_library.paths(), !m_art_wanted, error)) { toast(error, true); return; }
            m_art_wanted = !m_art_wanted;
            if (m_art_wanted) get_art(); else m_art_stop = true;
        }, 0, 58) + 16;
        if (!all) button("art-now", bx, y + h - 82, "Try again", kRefresh, [this] { get_art(); }, m_art_busy ? 4 : 0, 58);
        y += h + 28;
    }
    {
        const float line = 56, h = 172 + std::max(1.f, float(m_found.size())) * line + 86;
        panel(x, y, w, h);
        c.icon(kFolder, x + 30, y + 24, 34, kAmber);
        c.text(Font::SemiBold, 27, x + 80, y + 41, "Disc images", kText);
        c.text(Font::Regular, 23, x + 30, y + 90, "Copy the images (.iso) of your own discs to this folder on the PS5. Each is found by itself.", kBody);
        c.text(Font::Medium, 24, x + 30, y + 130, m_library.paths().images(), kGold);
        float ly = y + 172;
        if (m_found.empty()) c.text(Font::Regular, 23, x + 30, ly + 22, m_images.looking() ? "Looking\xe2\x80\xa6" : "No images there yet.", kDim);
        for (const Image& i : m_found) {
            const Version* v = m_library.version(i.key);
            c.rect(x + 30, ly - 4, w - 60, 1, kLine);
            c.text(Font::Medium, 22, x + 30, ly + 24, i.name, kText, Align::Left, 520);
            c.text(Font::Regular, 21, x + 575, ly + 24, size_text(i.size), kSoft);
            std::string said = i.why;
            if (!said.empty()) said[0] = char(std::toupper((unsigned char)said[0]));
            Colour ink = kErr;
            if (v) {
                std::string title = v->game;
                for (const Game& g : m_library.games()) if (g.id == v->game) title = short_title(g.title);
                said = title + ", " + region_label(v->name);
                ink = kOk;
                if (i.part) { said += ": still being copied, or damaged"; ink = kAmber; }
            }
            c.text(Font::Medium, 21, x + w - 30, ly + 24, said, ink, Align::Right, 690);
            ly += line;
        }
        button("look", x + 30, y + h - 82, m_images.looking() ? "Looking\xe2\x80\xa6" : "Look again", kRefresh, [this] { m_looked = -100; }, 0, 58);
        y += h + 28;
    }
    {
        int ready = 0;
        for (const GameState& s : m_states) ready += s.set_up.there;
        const float h = 136;
        panel(x, y, w, h);
        c.icon(kDisc, x + 30, y + 24, 34, kAmber);
        c.text(Font::SemiBold, 27, x + 80, y + 41, "Storage", kText);
        c.text(Font::Regular, 23, x + 30, y + 95, (m_free ? size_text(m_free) + " free. " : std::string()) + (ready ? plural(ready, "game is", "games are") + " set up. Remove one with the Options button on Games." : std::string("No game is set up yet.")), kBody);
        y += h + 28;
    }
    {
        const SDL_FRect at{x, y, w, 178};
        const bool lit = item("licences", at, [this] { go(Page::Licences); });
        panel(at.x, at.y, at.w, at.h, lit);
        c.icon(kBook, x + 30, y + 24, 34, kAmber);
        c.text(Font::SemiBold, 27, x + 80, y + 41, "About", kText);
        c.paragraph(Font::Regular, 23, x + 30, y + 92, "OpenRAC for PS5, an unofficial port of OpenRAC by its contributors. Not affiliated with OpenRAC, Sony Interactive Entertainment or Insomniac Games. Open source, GPL-3.0-or-later: credits and licences.", kBody, w - 130, 34);
        c.icon(kNext, x + w - 62, y + 74, 32, kSoft);
        focus_ring("licences", at, 12);
        y += 178 + 28;
    }
    end_scroll(y + 12);
}

void App::licences_page() {
    const float x = 260, w = 1400;
    begin_scroll(kHeader, kFoot);
    float y = kHeader + 52 - m_scroll;
    head(x, y, "Credits and licences", "Settings");
    static const std::pair<const char*, const char*> all[] = {
        {"OpenRAC", "The OpenRAC contributors, github.com/OpenRAC/OpenRAC. The games, the disc set-up, and this launcher's look, words and rules, from its launcher. GPL-3.0-or-later; each game's decompilation keeps its own licence."},
        {"The PS5 port", "github.com/Squiggy0007/openrac-ps5, GPL-3.0-or-later. Built on PS5_Vulkan, PS5_Mesa and PS5_PayloadSDK by Mihawk-99, ps5-payload-dev's SDK, Mesa's RADV and RUFFLE5."},
        {"SDL", "Sam Lantinga and the SDL contributors. Zlib licence."},
        {"LZMA SDK", "Igor Pavlov. Public domain."},
        {"stb_truetype", "Sean Barrett. MIT licence or public domain."},
        {"Inter", "The Inter Project Authors, github.com/rsms/inter. SIL Open Font License 1.1."},
        {"The games", "Ratchet & Clank is a trademark of Sony Interactive Entertainment. The games were made by Insomniac Games and High Impact Games. No game is included or downloaded: everything comes from your own disc."},
    };
    int n = 0;
    for (const auto& [name, text] : all) {
        const auto lines = c.wrap(Font::Regular, 22, text, w - 60);
        const float h = 76 + float(lines.size()) * 32;
        const std::string id = "l" + std::to_string(n++);
        const SDL_FRect at{x, y, w, h};
        const bool lit = item(id, at, {});
        panel(at.x, at.y, at.w, at.h, lit);
        c.text(Font::SemiBold, 26, x + 30, y + 38, name, kText);
        for (std::size_t i = 0; i < lines.size(); i++) c.text(Font::Regular, 22, x + 30, y + 80 + float(i) * 32, lines[i], kBody);
        focus_ring(id, at, 12);
        y += h + 14;
    }
    end_scroll(y + 12);
}

void App::dialog() {
    const float in = std::min(1.f, float((m_now - m_opened) / .14));
    c.rect(0, 0, Canvas::kWidth, Canvas::kHeight, Colour::hex(0, .62f * in));
    const Dialog& d = *m_dialog;
    const float w = d.list ? 720 : 940, x = 960 - w / 2;
    std::vector<std::string> lines;
    for (std::size_t from = 0; from <= d.text.size();) {  // blank lines stay
        const std::size_t to = std::min(d.text.find('\n', from), d.text.size());
        const auto part = c.wrap(Font::Regular, 24, d.text.substr(from, to - from), w - 96);
        if (part.empty()) lines.emplace_back();
        lines.insert(lines.end(), part.begin(), part.end());
        from = to + 1;
    }
    float text = 0;
    for (const std::string& l : lines) text += l.empty() ? 18 : 34;
    const float buttons = d.list ? float(d.buttons.size()) * 74 : 72;
    const float h = 104 + text + 30 + buttons + 36, y = 540 - h / 2 + (1 - in) * 14;
    c.round(x, y, w, h, 16, kPanelHi);
    c.text(Font::SemiBold, 32, x + 48, y + 56, d.title, kText, Align::Left, w - 96);
    float ty = y + 112;
    for (const std::string& l : lines) { if (!l.empty()) c.text(Font::Regular, 24, x + 48, ty, l, !l.empty() && l[0] == '/' ? kGold : kBody); ty += l.empty() ? 18 : 34; }
    float bx = x + 48, by = y + 104 + text + 30;
    // The list may change while one of its buttons runs: each takes what it does with it.
    for (std::size_t i = 0; i < d.buttons.size(); i++) {
        const Button& b = d.buttons[i];
        const auto run = [this, act = b.run] { m_dialog.reset(); if (act) act(); };
        const float bw = button("=" + std::to_string(i), bx, by, b.label, nullptr, run, b.danger ? 2 : b.primary && !d.list ? 1 : 0, 62, d.list ? w - 96 : 180);
        if (d.list) by += 74; else bx += bw + 18;
    }
}

// ---- a frame

void App::draw(double now) {
    for (int i = 0; i < 4; i++) {
        c.take_sent();
        paint(now);
        if (!c.take_sent()) break;
    }
    c.present();
}

void App::paint(double now) {
    m_now = now;
    if (m_checking == 2) {
        m_checker.join();
        m_checking = 0;
        m_update_error = m_checked_error;
        m_new = {};
        m_update_known = m_update_error.empty();
        if (update::compare(m_checked.build, m_here.build) > 0) {
            m_new = m_checked;
            toast("Build " + m_new.build + " is available. Get it in Settings.");
        } else if (m_update_asked) toast(m_update_known ? "This is the newest version." : "The check did not work: " + m_update_error, !m_update_known);
    }
    if (m_art_came != m_art_seen) { m_art_seen = m_art_came; c.look_again(); }
    if (m_jobs.ended() != m_seen_jobs) { m_seen_jobs = m_jobs.ended(); ended(); }
    if (m_images.changes() != m_seen_images) { m_seen_images = m_images.changes(); refresh(); }
    if (now - m_looked > 6 && !m_images.looking()) { m_looked = now; m_images.look(); }
    if (m_jobs.busy() && here().kind != GameState::Kind::Working && m_jobs.view().version == here().v->key && m_jobs.view().kind == "setup") refresh();

    m_items.clear();
    m_panels.clear();
    c.begin(kInk);
    switch (m_page) {
        case Page::Games: games_page(); break;
        case Page::Mods: mods_page(); break;
        case Page::Enhanced: enhanced_page(); break;
        case Page::Fixes: fixes_page(); break;
        case Page::Settings: settings_page(); break;
        case Page::Licences: licences_page(); break;
    }
    if (m_page == Page::Games || m_page == Page::Mods) rail();
    header();
    if (m_toast_until > now) {
        const float w = std::min(1300.f, c.width(Font::Medium, 24, m_toast) + 70), y = kFoot - 86;
        c.round(960 - w / 2, y, w, 62, 12, m_toast_bad ? kPanelHi.mix(kErr, .22f) : kPanelHi.mix(kAmber, .18f));
        c.text(Font::Medium, 24, 960, y + 31, m_toast, kText, Align::Centre, w - 60);
    }
    if (m_dialog) dialog();
    hints();
    m_before.swap(m_items);
    // What the player was on may be gone.
    if (!focused()) {
        std::string first;
        for (const Item& i : m_before) if (i.zone == zone()) { first = i.id; break; }
        if (!first.empty()) focus() = first;
        else if (!m_dialog && m_zone == 1 && (m_page == Page::Games || m_page == Page::Mods)) m_zone = 0;
    }
    
}
