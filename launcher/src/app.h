// The launcher: its pages and what the controller does on them. SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <atomic>
#include <thread>
#include <functional>
#include <memory>

#include "draw.h"
#include "jobs.h"
#include "update.h"

enum class Key { None, Up, Down, Left, Right, Ok, Back, Square, Triangle, L1, R1, Options };

// What a player can do with a game now (player.svelte.ts, playerState).
struct GameState {
    const Game* game = nullptr;
    const Version* v = nullptr;
    enum class Kind { SetUp, Unavailable, Working, Play, Levels, FindDisc, Blocked } kind = Kind::SetUp;
    enum class Tone { Ok, Warn, Info } tone = Tone::Info;
    std::string label, hint, status;
    const char* icon = nullptr;
    bool primary = false, disabled = false;
    Installed set_up;
    bool planned = false, program = false, levels_ready = false;
    std::string image;  // the one a set-up would read
    std::uint64_t needs = 0;
    std::string crash;    // the newest crash report the player has not put away
};

class App {
public:
    App(Library& library, Canvas& canvas);
    ~App();
    void key(Key k);
    void draw(double now);
    void paint(double now);
    bool quit() const { return m_quit; }
    bool still() const;  // nothing moves: it need not be drawn at the screen's rate

private:
    enum class Page { Games, Mods, Settings, Fixes, Enhanced, Licences };
    struct Item { std::string id; SDL_FRect at; int zone; std::function<void()> ok, square; std::function<void(int)> turn; };
    struct Button { std::string label; std::function<void()> run; bool primary = false, danger = false; };
    struct Dialog { std::string title, text; std::vector<Button> buttons; bool list = false; };

    // state
    void refresh();
    GameState state_of(const Game& g) const;
    GameState& here() { return m_states[m_game]; }
    std::string text_of_settings() const;
    void read_page();  // what the open page shows from files
    void ended();      // a job is over

    // doing
    void main_action();
    void set_up(bool then_play);
    void read_levels(bool then_play);
    std::vector<Step> level_steps(const Version& v, const std::string& disc) const;
    void play();
    void prepare_lighting();
    void set_enhanced(bool on);
    void change(const Setting& s, int by);
    void more();
    void texture_pack_list();
    void choose_pack(const std::string& path);
    void ask(std::string title, std::string text, std::vector<Button> buttons, bool list = false);
    std::string new_crash(const std::string& game) const;
    void toast(std::string text, bool bad = false);
    void look_for_update(bool asked);  // on a thread; asked: the player did, and is told either way
    void get_update();
    void get_art();  // on a thread, quietly: what is missing
    void unlock_games();
    void go(Page p);
    void pick(int game);

    // drawing
    void header();
    void hints();
    void rail();
    void games_page();
    void mods_page();
    void enhanced_page();
    void fixes_page();
    void settings_page();
    void licences_page();
    void dialog();
    float job_strip(float x, float y, float w, const JobView& j);
    float notice(float x, float y, float w, const std::string& text, bool bad, float room = 0);
    void panel(float x, float y, float w, float h, bool lit = false);
    void row(const std::string& id, float x, float y, float w, float h, std::function<void()> ok);
    bool item(const std::string& id, SDL_FRect at, std::function<void()> ok, std::function<void()> square = {}, std::function<void(int)> turn = {});
    void focus_ring(const std::string& id, SDL_FRect at, float r);
    float button(const std::string& id, float x, float y, const std::string& label, const char* icon, std::function<void()> run, int look, float h = 60, float w = 0);  // look: 0 plain, 1 gold, 2 danger, 3 off, 4 off for a moment
    void toggle(float x, float y, bool on);
    void chip(float x, float y, const std::string& text, Colour c, Align align = Align::Left);
    void mark(float x, float y, float h, Colour c);
    void head(float x, float& y, const std::string& title, const std::string& crumb);
    void begin_scroll(float top, float bottom);
    void end_scroll(float y);
    void keep_in_view(float height, float room);

    void move(Key k);
    int zone() const { return m_dialog ? 2 : m_zone; }
    const Item* focused() const;

    Library& m_library;
    Canvas& c;
    Jobs m_jobs;
    Images m_images;
    bool m_baker = false, m_quit = false;
    std::thread m_sweeper;
    std::atomic<bool> m_leaving{false};
    // updates: this app, and the newest there is
    update::Release m_here, m_new;
    std::string m_channel, m_update_error;
    bool m_update_known = false, m_update_asked = false, m_replaced = false;
    std::thread m_checker;
    std::atomic<int> m_checking{0};  // 1: on its thread; 2: done, to be read
    update::Release m_checked;
    std::string m_checked_error;
    // the games' pictures (art.h)
    bool m_art_wanted = true, m_art_all = false;
    double m_art_looked = -100;
    std::thread m_artist;
    std::atomic<int> m_art_came{0};
    std::atomic<bool> m_art_busy{false}, m_art_stop{false};
    int m_art_seen = 0;
    int m_found_clicks = 0;
    double m_found_at = -100;

    Page m_page = Page::Games;
    int m_game = 0;
    std::vector<GameState> m_states;
    std::vector<Image> m_found;
    std::vector<DifferenceGroup> m_fixes;
    std::string m_settings;
    Bake m_bake;
    std::string m_pack;  // the texture pack that is on, by name; empty: none
    std::string m_bake_of;
    std::uint64_t m_free = 0;
    int m_seen_jobs = 0, m_seen_images = 0;
    struct DiscPose { float turn, size, right, shown; };  // degrees, of its own size, to the right, how clear
    struct DiscMove { DiscPose from, to; double start; int want; };
    DiscPose pose(std::size_t n, bool picked);
    std::vector<DiscMove> m_discs;
    std::string m_logo_game;
    Colour m_logo_from, m_logo_ink;
    double m_logo_start = -1;
    double m_looked = -100, m_now = 0, m_moved = 0, m_opened = 0;
    bool m_then_play = false, m_details = false;
    std::string m_better;  // the version that gets Balanced once its lighting is whole
    std::string m_setting;  // the setting whose words show

    // focus: what the last frame drew, and where the player is in it
    std::vector<Item> m_items, m_before;
    std::vector<SDL_FRect> m_panels;  // drawn in this frame
    std::map<std::string, std::string> m_focus;  // by page and zone
    int m_zone = 0;                              // 0: the games' list, 1: the page
    std::string focus_key(int zone) const;
    std::string& focus() { return m_focus[focus_key(zone())]; }
    float m_scroll = 0, m_scroll_to = 0, m_top = 0, m_bottom = 0;
    std::unique_ptr<Dialog> m_dialog;
    std::string m_toast;
    bool m_toast_bad = false;
    double m_toast_until = 0;
};
