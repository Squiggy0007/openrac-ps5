// SPDX-License-Identifier: GPL-3.0-or-later
#include "jobs.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "host.h"

double now_seconds() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return double(t.tv_sec) + double(t.tv_nsec) * 1e-9;
}

std::uint64_t smallest_image() {
    const char* s = std::getenv("OPENRAC_MIN_IMAGE");
    return s ? std::strtoull(s, nullptr, 10) : 1'000'000'000;
}

namespace {

// progress.ts, STEP_WORDS
const char* step_words(const std::string& step) {
    static const std::pair<const char*, const char*> words[] = {
        {"read", "Reading levels"}, {"project", "Making the level's project"}, {"carry", "Carrying your changes over"}, {"pack", "Packing"},
        {"visibility", "Adding what the game can see"}, {"textures", "Showing your packs' textures"}, {"audio", "Writing the sounds"}};
    for (const auto& [name, said] : words) if (step == name) return said;
    return nullptr;
}

std::string time_left(double seconds) {
    if (seconds < 60) return "less than a minute left";
    const int m = int(std::lround(seconds / 60));
    return "about " + std::to_string(m) + (m == 1 ? " minute left" : " minutes left");
}

}  // namespace

Jobs::~Jobs() {
    stop();
    if (m_thread.joinable()) m_thread.join();
}

void Jobs::start(std::string kind, const Version& v, std::string title, std::vector<Step> steps) {
    if (m_busy || steps.empty()) return;
    if (m_thread.joinable()) m_thread.join();
    {
        const std::scoped_lock hold(m_lock);
        m_view = {};
        m_view.state = JobView::State::Running;
        m_view.kind = std::move(kind);
        m_view.version = v.key;
        m_view.title = std::move(title);
        m_view.steps = int(steps.size());
        m_lines.clear();
        m_game = v.game;
        m_began = now_seconds();
    }
    m_cancel = 0;
    m_final = false;
    m_busy = true;
    m_thread = std::thread([this, steps = std::move(steps)]() mutable { run(std::move(steps)); });
}

void Jobs::stop() {
    const std::scoped_lock hold(m_lock);
    if (!m_final) m_cancel = 1;
}

JobView Jobs::view() const {
    const std::scoped_lock hold(m_lock);
    JobView out = m_view;
    out.lines.assign(m_lines.begin(), m_lines.end());
    if (out.state == JobView::State::Running) out.seconds = now_seconds() - m_began;
    return out;
}

void Jobs::forget() {
    const std::scoped_lock hold(m_lock);
    if (!m_busy) m_view = {};
}

void Jobs::count(double done, double total, const std::string& note) {  // with the lock held
    m_view.percent = total > 0 ? std::fmin(100, done / total * 100) : -1;
    m_view.note = note;
    const double now = now_seconds();
    if (m_first_done < 0 || done < m_first_done) { m_first_done = done; m_first_at = now; m_view.left.clear(); }
    // Never a guess from one item (progress.ts, timeLeft).
    const double items = done - m_first_done, spent = now - m_first_at;
    m_view.left = spent >= 5 && done < total && (total <= 60 ? items >= 2 : items > total / 50) ? time_left(spent / items * (total - done)) : "";
}

void Jobs::line(const char* raw) {
    // ps5_run.py: how much of the disc is copied (looking at the thousands of files themselves takes the disk's time)
    if (constexpr std::string_view copied = "openrac-copied: "; std::strncmp(raw, copied.data(), copied.size()) == 0) {
        const std::scoped_lock hold(m_lock);
        if (m_total) { const std::uint64_t n = std::min(std::strtoull(raw + copied.size(), nullptr, 10) + 0ull, m_total + 0ull); count(double(n), double(m_total), size_text(n) + " of " + size_text(m_total)); }
        return;
    }
    // ps5_update.py: how much there is to write, and that it now puts the files in their place
    if (unsigned long long n = 0; std::sscanf(raw, "openrac-total: %llu", &n) == 1) { const std::scoped_lock hold(m_lock); m_total = n; return; }
    if (std::strncmp(raw, "openrac-point-of-no-return", 26) == 0) {
        const std::scoped_lock hold(m_lock);
        if (!m_cancel) m_view.final = m_final = true;
        m_view.phase = "Putting the new version in place";
        m_view.percent = -1;
        m_view.note = "Leave the PS5 on";
        m_view.left.clear();
        return;
    }
    if (long n = 0; std::sscanf(raw, "openrac-files: %ld", &n) == 1) {     // a sign of life between two levels
        const std::scoped_lock hold(m_lock);
        m_view.note = m_view.note.substr(0, m_view.note.find(" \xc2\xb7 ")) + " \xc2\xb7 " + std::to_string(n) + " files written";
        return;
    }
    host_log(raw);
    std::string text = raw;
    while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) text.pop_back();
    const std::scoped_lock hold(m_lock);
    constexpr std::string_view mark = "openrac-progress: ";
    if (text.compare(0, mark.size(), mark) == 0) {
        char step[32] = {};
        int done = -1, total = -1, level = -1;
        const int n = std::sscanf(text.c_str() + mark.size(), "%31[a-z] %d/%d %d", step, &done, &total, &level);
        const char* words = n >= 1 ? step_words(step) : nullptr;
        if (!words) return;
        m_view.phase = words;
        if (n >= 3) count(done, total, (level >= 0 ? level_name(m_game, level) + ", " : "") + std::to_string(done) + " of " + std::to_string(total));
        else { m_view.percent = -1; m_view.note.clear(); m_view.left.clear(); m_first_done = -1; }
        return;
    }
    if (m_id == "probe-bake") {  // progress.ts: one count for the whole bake, and lines that are no use to a player
        double percent = 0;
        if (std::sscanf(text.c_str(), "Lighting %lf%%", &percent) == 1) {
            m_view.percent = std::fmin(100, std::fmax(0, percent));
            const std::size_t open = text.rfind('(');
            m_view.left = open != std::string::npos && text.back() == ')' ? text.substr(open + 1, text.size() - open - 2) : "";
            char t[16];
            std::snprintf(t, sizeof t, "%.0f%%", m_view.percent);
            m_view.note = t;
            return;
        }
        for (const char* no : {"Probe build context: ", "openrac-output: ", "[info] GPU driver:", "[info] adaptive ", "[info] layered placement:"}) if (text.compare(0, std::strlen(no), no) == 0) return;
        int at = 0, of = 0, level = 0, used = 0;
        if (std::sscanf(text.c_str(), "[%d/%d] level_%d: %n", &at, &of, &level, &used) == 3 && used) {
            const std::string rest = text.substr(std::size_t(used));
            text = (rest.compare(0, 6, "failed") == 0 ? "\xc3\x97 " : "\xe2\x9c\x93 ") + level_name(m_game, level) + " \xc2\xb7 " + rest + " [" + std::to_string(at) + "/" + std::to_string(of) + "]";
        } else if (std::sscanf(text.c_str(), "level_%d | %n", &level, &used) == 1 && used) text = level_name(m_game, level) + " \xc2\xb7 " + text.substr(std::size_t(used));
        for (std::size_t p; (p = text.find(" | ")) != std::string::npos;) text.replace(p, 3, " \xc2\xb7 ");
    }
    if (text.find_first_not_of(" \t") == std::string::npos) return;
    m_lines.push_back(text);
    while (m_lines.size() > 200) m_lines.pop_front();
}

// times.txt in the player's folder: how long each step took, a line each, the newest last.
static void note_time(const std::string& what, double seconds, const char* how) {
    std::FILE* f = std::fopen((std::string(host_data_root()) + "/times.txt").c_str(), "a");
    if (!f) return;
    const time_t now = time(nullptr);
    tm t{};
    localtime_r(&now, &t);
    const int s = int(std::lround(seconds));
    std::fprintf(f, "%04d-%02d-%02d %02d:%02d  %-44s %3d min %02d s  %s\n", t.tm_year + 1900, t.tm_mon + 1, t.tm_mday, t.tm_hour, t.tm_min, what.c_str(), s / 60, s % 60, how);
    std::fclose(f);
}

void Jobs::run(std::vector<Step> steps) {
    int status = 0;
    std::string error;
    for (std::size_t i = 0; i < steps.size() && !status && !m_cancel; i++) {
        const Step& s = steps[i];
        {
            const std::scoped_lock hold(m_lock);
            m_view.phase = s.phase;
            m_view.step = int(i) + 1;
            m_view.percent = -1;
            m_view.note.clear();
            m_view.left.clear();
            m_first_done = -1;
            m_id = s.id;
            m_total = s.grows.empty() && !s.own ? 0 : s.to;
        }
        const double began = now_seconds();
        host_log(("== " + s.id + (s.baker ? "" : " " + s.script)).c_str());
        std::vector<const char*> argv;
        for (const std::string& a : s.args) argv.push_back(a.c_str());
        const auto each = [](void* self, const char* text) { static_cast<Jobs*>(self)->line(text); };
        if (s.own) status = s.own([this](const std::string& text) { line(text.c_str()); }, [this] { return !m_cancel; });
        else status = s.baker ? host_run_baker(int(argv.size()), argv.data(), each, this, &m_cancel) : host_run_python(s.script.c_str(), int(argv.size()), argv.data(), each, this, &m_cancel);
        note_time(m_view.version + "  " + s.phase, now_seconds() - began, m_cancel ? "stopped" : status ? "failed" : "done");
        // What a stopped or broken step had copied: up to a whole disc, and nothing reads it.
        if (std::string why; (status || m_cancel) && !s.grows.empty() && !files::remove_tree(s.grows, why)) host_log(why.c_str());
    }
    {
        const std::scoped_lock hold(m_lock);
        m_view.seconds = now_seconds() - m_began;
        if (m_cancel) m_view.state = JobView::State::Stopped;
        else if (status) {
            m_view.state = JobView::State::Failed;
            // The extractor's own words: its last "error NNNN: ..." line, else the last line there is.
            for (const std::string& l : m_lines) if (l.compare(0, 6, "error ") == 0) error = l;
            if (error.empty()) error = m_lines.empty() ? "It ended with status " + std::to_string(status) + "." : m_lines.back();
            m_view.error = error;
        } else m_view.state = JobView::State::Done;
        host_log(("== job " + m_view.kind + " " + m_view.version + ": status " + std::to_string(status) + (m_cancel ? ", stopped" : "")).c_str());
    }
    m_busy = false;
    m_ended++;
}

// ---- images

Images::~Images() { if (m_thread.joinable()) m_thread.join(); }

std::vector<Image> Images::found() const {
    const std::scoped_lock hold(m_lock);
    return m_found;
}

void Images::look() {
    if (m_looking) return;
    if (m_thread.joinable()) m_thread.join();
    m_looking = true;
    m_thread = std::thread([this] { run(); });
}

void Images::run() {
    const std::string dir = m_library.paths().images();
    files::make_dirs(dir);
    // path, size, change time, version (or ? and why), a tab between
    std::map<std::string, Image> known;
    const std::string kept = files::read(m_cache).value_or("");
    for (std::size_t from = 0; from < kept.size();) {
        const std::size_t to = std::min(kept.find('\n', from), kept.size());
        Strings part{""};
        for (std::size_t i = from; i < to; i++) if (kept[i] == '\t') part.emplace_back(); else part.back() += kept[i];
        if (part.size() == 4) { Image i; i.path = part[0]; i.size = std::strtoull(part[1].c_str(), nullptr, 10); i.changed = std::strtoll(part[2].c_str(), nullptr, 10); i.key = part[3]; known[i.path] = i; }
        from = to + 1;
    }
    const std::vector<Image> before = found();
    std::vector<Image> all;
    for (const std::string& name : files::list(dir)) {
        std::string end = name.size() > 4 ? name.substr(name.size() - 4) : "";
        for (char& c : end) c = char(std::tolower(static_cast<unsigned char>(c)));
        struct stat s;
        if (name[0] == '.' || end != ".iso" || stat((dir + "/" + name).c_str(), &s) != 0 || !S_ISREG(s.st_mode)) continue;
        Image i;
        i.path = dir + "/" + name;
        i.name = name;
        i.size = std::uint64_t(s.st_size);
        i.changed = std::int64_t(s.st_mtime);
        const auto it = known.find(i.path);
        const auto same = std::find_if(before.begin(), before.end(), [&](const Image& b) { return b.path == i.path && b.size == i.size && b.changed == i.changed; });
        // Only whole images that were recognised are kept in the file: a newer OpenRAC may know the others.
        if (same != before.end()) i = *same;
        else if (it != known.end() && it->second.size == i.size && it->second.changed == i.changed && m_library.version(it->second.key)) i.key = it->second.key;
        else {
            identify(m_library.games(), i, smallest_image());
            host_log(("image " + i.name + ": " + (i.key.empty() ? i.why : i.key) + (i.part ? ", not whole" : "")).c_str());
        }
        all.push_back(i);
        const std::scoped_lock hold(m_lock);
        if (all.size() > m_found.size()) m_found = all;
    }
    std::string text, error;
    for (const Image& i : all) if (!i.key.empty() && !i.part) text += i.path + "\t" + std::to_string(i.size) + "\t" + std::to_string(i.changed) + "\t" + i.key + "\n";
    if (text != kept) files::write_whole(m_cache, text, error);
    {
        const std::scoped_lock hold(m_lock);
        m_found = all;
        const auto differs = [](const Image& a, const Image& b) { return a.path != b.path || a.key != b.key || a.size != b.size || a.why != b.why; };
        if (all.size() != before.size() || !std::equal(all.begin(), all.end(), before.begin(), before.end(), [&](const Image& a, const Image& b) { return !differs(a, b); })) m_changes++;
    }
    m_looking = false;
}
