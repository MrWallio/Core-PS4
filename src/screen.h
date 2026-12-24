#pragma once
// What the app looks like. Colours, corners and layout follow Core Launcher's Theme.xaml and HomePage.xaml,
// about 1.65 times larger to be readable on a TV.

#include "updates_online.h"
#include "canvas.h"
#include "games.h"
#include "jailbreak.h"
#include "settings.h"

namespace core {

constexpr const char* app_version = "01.00";   // The PS4 wants two digits. Players see v1.00
constexpr int logo_size = 72, games_per_page = 8;

enum class Item { game, host, address, play, test, apply, purge, backend, console, psn, updates };
enum class Patch { none, current, outdated };

struct View {
    Item focus = Item::host;
    Game game;
    Host host;
    Options options;
    Patch patch = Patch::none;
    Jailbreak jailbreak;
    std::string updates, updates_button;
    std::vector<std::string> activity;  // Newest last
    std::string edit;                   // Address being edited digit by digit, or empty
    size_t cursor = 0;
    const std::vector<Game>* list = nullptr;  // Set while choosing a game
    size_t pick = 0;
    bool extra() const { return focus >= Item::backend; }
};

namespace theme {
constexpr Color page = {11, 13, 17}, sidebar = {15, 18, 23}, card = {21, 25, 34}, field = {28, 33, 44}, line = {38, 44, 56};
constexpr Color focus = {29, 47, 82};
constexpr Color hero[] = {{26, 44, 78}, {20, 26, 38}, {17, 21, 30}}, letter = {0, 227, 165};
constexpr Color text = {232, 234, 240}, muted = {140, 147, 166}, white = {255, 255, 255};
constexpr Color blue = {76, 141, 255}, light_blue = {106, 160, 255}, green = {63, 185, 80}, amber = {210, 153, 34}, grey = {90, 98, 117}, subtle = {92, 100, 119};
}  // namespace theme

class Screen {
public:
    Canvas canvas;
    std::string logo;

    void draw_loading() {
        using namespace theme;
        canvas.fill(page);
        canvas.picture(924, 440, logo_size, 18, logo);
        centred(960, 580, "Checking Fortnite...", 28, muted);
    }

    void draw(const View& view) {
        canvas.fill(theme::page);
        draw_sidebar(view);
        if (view.list) draw_games(view);
        else if (view.extra()) draw_extra(view);
        else draw_home(view);
        canvas.text(left, 1036, view.list ? "Up / Down  Move     Left / Right  Page     X  Choose     Circle  Back"
            : !view.edit.empty() ? "Left / Right  Digit     Up / Down  Change     X  Save     Circle  Cancel"
            : "D-pad  Move     X  Select     L1 / R1  Switch page", 22, theme::muted);
        const std::string credit = "Made by MrWallio";
        canvas.text(right - canvas.width(credit, 22), 1036, credit, 22, theme::muted);
    }

private:
    static constexpr int left = 434, right = 1878, full = right - left;

    void centred(int x, int baseline, const std::string& value, int size, Color color, bool bold = false) {
        canvas.text(x - canvas.width(value, size) / 2, baseline, value, size, color, bold);
    }
    void dot(int x, int y, Color color) { canvas.box(x, y, 14, 14, 7, color); }
    static Color patch_color(const View& view) {
        return view.patch == Patch::none ? theme::grey : view.patch == Patch::outdated || !view.jailbreak.plugin_loader ? theme::amber : theme::green;
    }
    // Buttons and fields: the selected one gets a blue outline.
    void control(int x, int y, int w, int h, int radius, Color fill, bool focused) {
        canvas.card(x, y, w, h, radius, focused ? theme::focus : fill, focused ? theme::blue : theme::line, focused ? 3 : 2);
    }

    void draw_sidebar(const View& view) {
        using namespace theme;
        canvas.box(0, 0, 378, screen_height, 0, sidebar);
        canvas.box(378, 0, 2, screen_height, 0, line);
        canvas.picture(40, 44, logo_size, 18, logo);
        canvas.text(130, 80, "CORE", 36, text, true);
        canvas.text(130, 110, "PS4", 22, subtle);
        const char* pages[] = {"Home", "Extra settings"};
        for (int i = 0; i < 2; ++i) {
            const int top = 172 + i * 70;
            const bool active = view.extra() == (i == 1);
            if (active) {
                canvas.box(24, top, 330, 60, 10, field);
                canvas.box(24, top + 16, 5, 28, 2, blue);
            }
            canvas.text(56, top + 39, pages[i], 26, active ? text : muted);
        }
        canvas.card(24, 938, 330, 56, 13, card, line);
        dot(46, 959, patch_color(view));
        canvas.text(74, 974, view.patch == Patch::current ? "Patched" : view.patch == Patch::outdated ? "Settings changed" : "Not patched", 22, text);
        canvas.text(40, 1036, shown_version(app_version), 22, subtle);
    }

    void draw_heading(const std::string& value) { canvas.text(left, 104, value, 44, theme::text, true); }

    void draw_field(int x, int w, const char* label, const std::string& value, bool focused) {
        canvas.text(x, 372, label, 19, theme::muted, true);
        control(x, 388, w, 66, 10, theme::field, focused);
        canvas.text(x + 20, 431, canvas.fit(value, 27, w - 36), 27, theme::text);
    }

    void draw_home(const View& view) {
        using namespace theme;
        draw_heading("Home");
        canvas.box(left, 140, full, 366, 23, line);
        canvas.hero(left + 2, 142, full - 4, 362, 21, hero, letter);
        int x = canvas.text(482, 200, "CORE", 21, blue, true);
        canvas.box(x + 16, 184, 2, 17, 0, subtle);
        canvas.text(x + 34, 200, "FORTNITE PRIVATE SERVER", 19, muted, true);
        const bool none = view.game.id.empty();
        canvas.text(482, 274, none ? "No game selected" : canvas.fit(view.game.fortnite.empty() ? view.game.name : "Fortnite " + view.game.fortnite, 54, 870), 54, text, true);
        if (!none) canvas.text(482, 314, "Package " + view.game.version + (view.game.fortnite.empty() || view.game.in_core() ? "" : "     Core has no game server for this version"), 23, muted);
        draw_field(482, 250, "GAME", none ? "Choose" : view.game.id, view.focus == Item::game);
        draw_field(752, 250, "PLAY ON", view.host.name, view.focus == Item::host);
        draw_field(1022, 350, "ADDRESS", view.edit.empty() ? view.host.address + ":" + std::to_string(view.host.port) : "", view.focus == Item::address);
        x = 1042;
        for (size_t i = 0; i < view.edit.size(); ++i) {
            const int next = canvas.text(x, 431, view.edit.substr(i, 1), 27, i == view.cursor ? blue : text);
            if (i == view.cursor) canvas.box(x, 439, next - x, 4, 2, blue);
            x = next;
        }

        canvas.card(1402, 172, 444, 302, 20, {20, 26, 36}, line);
        dot(1434, 204, patch_color(view));
        canvas.text(1460, 218, "STATUS", 19, muted, true);
        canvas.text(1434, 260, none ? "Choose a game" : view.patch == Patch::none ? "Ready to patch"
            : view.patch == Patch::outdated ? "Settings changed" : !view.jailbreak.goldhen ? "GoldHEN is not running"
            : !view.jailbreak.plugin_loader ? "Turn on GoldHEN plugins" : "Ready to play", 27, text);
        const bool play = view.focus == Item::play;
        if (play) canvas.box(1428, 312, 392, 96, 15, white);
        canvas.box(1433, 317, 382, 86, 10, play ? light_blue : blue);
        const int label = canvas.width("PLAY", 32) + 44, start = 1624 - label / 2;
        canvas.play_icon(start, 346, 28, white);
        canvas.text(start + 44, 371, "PLAY", 32, white, true);
        centred(1624, 446, "Applies the patch, then launches", 20, muted);

        const char* actions[][2] = {{"Test connection", "See if the backend answers"},
                                    {"Apply", "Save the patch without launching"},
                                    {"Purge modifications", "Put the game back to vanilla"}};
        canvas.card(left, 530, full, 128, 17, card, line);
        for (int i = 0; i < 3; ++i) {
            const int card_x = left + i * full / 3;
            if (static_cast<int>(view.focus) == static_cast<int>(Item::test) + i) control(card_x, 530, full / 3, 128, 17, card, true);
            canvas.text(card_x + 28, 586, actions[i][0], 28, text);
            canvas.text(card_x + 28, 624, actions[i][1], 21, muted);
        }
        draw_activity(view);
    }

    void draw_activity(const View& view) {
        using namespace theme;
        canvas.text(left, 712, "RECENT ACTIVITY", 19, muted, true);
        canvas.card(left, 730, full, 246, 17, card, line);
        for (size_t i = 0; i < view.activity.size(); ++i) {
            const bool newest = i + 1 == view.activity.size();
            canvas.text(left + 28, 783 + static_cast<int>(i) * 52, canvas.fit(view.activity[i], 25, full - 56), 25, newest ? text : muted);
        }
    }

    void draw_extra(const View& view) {
        using namespace theme;
        draw_heading("Extra settings");
        const char* rows[][2] = {{"Backend type", "The server software running on your host"},
                                 {"Unlock game console", "F8 on a USB keyboard, with cheat commands. Fortnite 4.1 only"},
                                 {"Skip PlayStation sign-in", "Goes straight to the email and password login"},
                                 {"Updates", view.updates.c_str()}};
        const bool on[] = {false, view.options.console, view.options.skip_psn};
        for (int i = 0; i < 4; ++i) {
            const int top = 140 + i * 135;
            control(left, top, full, 120, 17, card, static_cast<int>(view.focus) == static_cast<int>(Item::backend) + i);
            canvas.text(left + 32, top + 54, rows[i][0], 29, text);
            canvas.text(left + 32, top + 92, rows[i][1], 22, muted);
            if (i == 3) {
                canvas.card(right - 256, top + 28, 220, 68, 12, field, line);
                centred(right - 146, top + 71, view.updates_button, 25, text);
                continue;
            }
            if (i > 0) {
                const int x = right - 116;
                canvas.card(x, top + 40, 80, 44, 22, on[i] ? blue : field, on[i] ? blue : subtle);
                canvas.box(x + (on[i] ? 44 : 8), top + 48, 28, 28, 14, on[i] ? white : muted);
                continue;
            }
            canvas.card(right - 520, top + 28, 484, 68, 12, page, line);
            for (int b = 0; b < 3; ++b) {
                const bool selected = static_cast<int>(view.host.backend) == b;
                const int x = right - 514 + b * 158;
                if (selected) canvas.box(x, top + 34, 156, 56, 8, blue);
                centred(x + 78, top + 71, backend_names[b], 25, selected ? white : muted);
            }
        }
        draw_activity(view);
    }

    void draw_games(const View& view) {
        using namespace theme;
        draw_heading("Choose a game");
        const auto& games = *view.list;
        const size_t first = view.pick / games_per_page * games_per_page;
        for (size_t i = first; i < std::min(first + games_per_page, games.size()); ++i) {
            const int top = 140 + static_cast<int>(i - first) * 94;
            control(left, top, full, 82, 14, card, i == view.pick);
            canvas.text(left + 28, top + 52, canvas.fit(games[i].name, 27, 900), 27, text);
            canvas.text(1430, top + 52, games[i].id, 25, muted);
            canvas.text(1740, top + 52, games[i].fortnite.empty() ? games[i].version : games[i].fortnite, 25, muted);
        }
        if (!view.activity.empty()) canvas.text(left, 940, view.activity.back(), 25, text);
        const std::string pages = "Page " + std::to_string(view.pick / games_per_page + 1) + " of " + std::to_string((games.size() - 1) / games_per_page + 1);
        canvas.text(right - canvas.width(pages, 22), 940, pages, 22, muted);
    }
};

}  // namespace core
