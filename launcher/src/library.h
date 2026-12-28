// OpenRAC's games, what is set up of them and what can be done with each, from OpenRAC's own files. The rules are its
// launcher's (launcher/core/src: catalog.rs, actions.rs, install.rs, enhanced.rs, differences.rs).
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "json.h"

using Strings = std::vector<std::string>;

struct Need { std::string path, from; };
struct Action {
    std::string id, label, description, kind, state, program, artifact, makes, warning;
    Strings args;
    std::vector<Need> needs;
};
struct Version {
    std::string game, name, key;  // rac1, ntsc, rac1/ntsc
    std::string region, serial;
    std::uint64_t disc_size = 0, boot_size = 0;
    std::string boot_sha1, boot_sha256;
    bool locked = false;  // there to be found, and not found yet
    double percent = -1;  // code rebuilt so far; -1 unknown
    std::vector<Action> actions;
    const Action* action(std::string_view id) const;
    std::string id() const { return game + "-" + name; }
};
struct Game {
    std::string id, title, short_name;
    int year = 0;
    std::vector<Version> versions;
};

// What is set up of a game (install.rs, state).
struct Installed {
    bool there = false;
    std::string version;  // rac1/ntsc
    std::string image;    // the image's name, as the extractor noted it
    std::string reads;         // the disc image it reads, where the player has it
    bool reads_there = true;
};

struct Image {
    std::string path, name;
    std::uint64_t size = 0;
    std::int64_t changed = 0;
    std::string key;  // rac1/ntsc; empty when unknown
    std::string why;  // why not, in the extractor's words
    bool part = false;  // smaller than the disc: still being copied, or damaged
};

// One action with its placeholders filled in (actions.rs, plan).
struct Plan {
    std::string program;  // "{python}", "{artifact}" stay as they are: the host has its own
    Strings args;
};

struct Paths {
    std::string tools, data, app;
    std::string install() const { return data; }                                              // the launcher's install folder
    std::string game_data(const std::string& game) const { return data + "/active/" + game + "/data"; }
    std::string images() const { return data + "/iso"; }
    std::string settings(const Version& v) const { return data + "/settings/" + v.id() + ".ini"; }
};

namespace files {
bool exists(const std::string& path);
bool is_dir(const std::string& path);
std::optional<std::string> read(const std::string& path);
bool write_whole(const std::string& path, const std::string& text, std::string& error);  // beside, then renamed
Strings list(const std::string& dir);                                                     // names, sorted
bool make_dirs(const std::string& path);
// Links are taken away, never followed. go_on: asked before each file; false ends it.
bool remove_tree(const std::string& path, std::string& error, const std::function<bool()>& go_on = {});
}  // namespace files

// Games there to be found (game.json, "locked"): not playable until the player finds them (OpenRAC's unlock.ts).
Strings unlocked(const Paths& paths);

class Library {
public:
    explicit Library(Paths paths) : m_paths(std::move(paths)) {}
    bool load(std::string& error);  // the catalogue and the actions
    const Paths& paths() const { return m_paths; }
    const std::vector<Game>& games() const { return m_games; }
    const Version* version(const std::string& key) const;

    Installed installed(const std::string& game) const;
    // The version a player means by "this game" (player.svelte.ts, playerVersion): the one set up, else the first with
    // an image, else the first with a program here, else the first.
    const Version& chosen(const Game& game, const std::vector<Image>& images) const;
    const Image* image_of(const std::string& key, const std::vector<Image>& images) const;
    // The image a step reads: the one in the folder, else the one the set-up kept.
    std::string disc_of(const Version& v, const std::vector<Image>& images) const;
    bool has_program(const Version& v) const;
    bool done(const Version& v, const Action& a) const;             // its artifact, or what it makes, is there
    std::string missing(const Version& v, const Action& a) const;   // the first need that is not there; empty: none

    std::optional<Plan> plan(const Version& v, const Action& a, const std::string& disc, std::string& error) const;
    // The set-up from an image, for any game (install.rs, plan_extract).
    bool read_from(const Version& v, const std::string& image, std::string& error) const;  // the image has another name or place now
    Plan plan_extract(const Version& v, const std::string& disc) const;
    Strings play_args(const Version& v, std::string& error) const;
    bool uninstall(const Version& v, std::string& error) const;
    std::string absolute(const std::string& path) const;  // under the tools, or a player's folder in the data

private:
    std::optional<std::string> fill(const std::string& text, const Version& v, const std::string& disc, std::string& error) const;
    Paths m_paths;
    std::vector<Game> m_games;
};

// install.rs, player_folder: assets/port/rac1/ntsc/x -> <data>/active/rac1/data/port/ntsc/x; empty for any other path.
std::string player_folder(const Paths& paths, const std::string& relative);

// The image's version by its boot executable, as tools/extractor.py's validate decides it.
void identify(const std::vector<Game>& games, Image& image, std::uint64_t smallest);

// Names as the launcher shows them (labels.ts, format.ts).
std::string shown_title(const std::string& title);
std::string short_title(const std::string& title);
std::pair<std::string, std::string> title_lines(const std::string& title);
std::string region_label(const std::string& version);
std::string level_name(const std::string& game, int number);
std::string size_text(std::uint64_t bytes);
std::string percent_text(double percent);
std::string elapsed_text(double seconds);

// ---- the game's settings file, a line at a time (differences.rs)
namespace ini {
std::optional<bool> read_switch(const std::string& text, const std::string& key);
std::optional<std::string> read_value(const std::string& text, const std::string& key);
std::string with_value(const std::string& text, const std::string& key, const std::string& value);
}  // namespace ini

// ---- Enhanced graphics (enhanced.rs)
struct Choice { std::string value, name; };
struct Setting {
    std::string key, name, kind, description;  // kind: bool, float, choice
    std::string normal;                        // the default, as the file has it
    std::vector<Choice> choices;
    double min = 0, max = 0, step = 0;
    bool advanced = false;
};
struct Bake {
    bool available = false, baker = false;
    int levels = 0, ready = 0, failed = 0, partial = 0;
};
namespace enhanced {
bool supported(const Version& v);
const std::vector<Setting>& settings();
std::string read(const std::string& text, const Setting& s);
bool on(const std::string& text);
bool set(const Paths& paths, const Version& v, const std::string& key, const std::string& value, std::string& error);
bool set_enabled(const Paths& paths, const Version& v, bool on, const char* preset, std::string& error);
// Counts the levels whose lighting is there and made from the levels as they are. The baker checks more (its own
// version, water, modded levels) and only makes again what it must.
Bake bake_status(const Library& library, const Version& v, bool baker);
bool delete_bakes(const Library& library, const Version& v, std::string& error);
}  // namespace enhanced

// ---- Fixes and changes (differences.rs)
struct Difference {
    std::string id, kind, group, name, original, port, key;  // key: a fix's setting
    bool normal = true, on = true;
};
struct DifferenceGroup {
    std::string id, title, about;
    std::vector<Difference> entries;
    std::string summary() const;
};
std::vector<DifferenceGroup> differences(const Paths& paths, const Version& v);
bool set_fix(const Paths& paths, const Version& v, const std::string& key, bool on, std::string& error);
