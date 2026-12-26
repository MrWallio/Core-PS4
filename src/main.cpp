#include "jailbreak.h"
#include "keyboard.h"
#include "ps4.h"
#include "screen.h"
#include "updater.h"

#include <orbis/Pad.h>
#include <sstream>

using namespace core;

std::stringstream debugLogStream;  // Used by the OpenOrbis graphics code

namespace {

void show(Scene2D& scene, int& frame) {
    scene.SubmitFlip(frame);
    scene.FrameWait(frame);
    scene.FrameBufferSwap();
    ++frame;
}

bool load_game_files(GameFiles& files, std::string& plugin) {
    return read_file("/app0/assets/misc/coreps4.prx", plugin) &&
           read_file("/app0/assets/misc/DefaultEngine.ini", files.engine) &&
           read_file("/app0/assets/misc/DefaultInput.ini", files.input) &&
           read_file("/app0/assets/misc/PS4Engine.ini", files.ps4_engine) &&
           read_file("/app0/assets/misc/ChatWidget.uasset", files.widget_asset) &&
           read_file("/app0/assets/misc/ChatWidget.uexp", files.widget_exp) &&
           read_file("/app0/assets/misc/Athena_PlayerController.uasset", files.player_asset) &&
           read_file("/app0/assets/misc/Athena_PlayerController.uexp", files.player_exp);
}

// Moves the selection the way the controls are laid out on screen.
Item move(Item from, bool up, bool down, bool left, bool right) {
    const int item = static_cast<int>(from);
    const auto cycle = [&](Item first, int count, bool backwards) {
        const int start = static_cast<int>(first);
        return static_cast<Item>(start + (item - start + (backwards ? count - 1 : 1)) % count);
    };
    if (from >= Item::backend) return up || down ? cycle(Item::backend, 3, up) : from;
    const bool top_row = from <= Item::play;
    if (left || right) return top_row ? cycle(Item::game, 4, left) : cycle(Item::test, 3, left);
    if (!up && !down) return from;
    constexpr Item below[] = {Item::test, Item::test, Item::apply, Item::purge};
    constexpr Item above[] = {Item::game, Item::address, Item::play};
    return top_row ? below[item] : above[item - static_cast<int>(Item::test)];
}

}  // namespace

int main() {
    auto& scene = *new Scene2D(screen_width, screen_height, 4);
    auto& screen = *new Screen;
    if (!scene.Init(0xC000000, 2) || !scene.InitFont(&screen.canvas.font, "/app0/assets/fonts/Gontserrat-Regular.ttf", 36)) return 1;
    int frame = 0;
    read_file("/app0/assets/misc/logo.rgba", screen.logo);
    screen.draw_loading();
    screen.canvas.present(scene);
    show(scene, frame);

    // Read our own files first: raising permissions moves the app out of the sandbox where /app0 lives.
    GameFiles game_files;
    std::string plugin;
    const bool files_ready = load_game_files(game_files, plugin);

    int pad = -1, user = -1;
    OrbisUserServiceInitializeParams user_parameters{};
    user_parameters.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&user_parameters);
    if (sceUserServiceGetInitialUser(&user) == 0 && scePadInit() == 0) pad = scePadOpen(user, 0, 0, nullptr);

    Keyboard keyboard;
    keyboard.load();
    const WebPageService web_pages = find_web_page();
    WebPage page;
    std::string page_address;
    LaunchService launch_service;
    launch_service.find();
    const bool permitted = raise_permissions();
    launch_service.find();
    const bool goldhen = goldhen_answers();
    bool loader_on = plugin_loader_on();
    std::vector<Game> games = find_games();

    Settings settings;
    std::string saved, message = "Choose a host, then press Play.";
    sceKernelMkdir("/data/core-ps4", 0777);
    if (read_file(settings_path, saved) && !read_settings(saved, settings)) {
        message = "settings.ini could not be understood. Using default hosts.";
    }
    if (!files_ready) message = "The app's own files are missing. Reinstall Core-PS4.";
    else if (pad < 0) message = "Controller unavailable.";
    else if (!permitted) message = "GoldHEN permissions unavailable. Load GoldHEN, then reopen this app.";

    else if (goldhen && !loader_on) message = loader_off;
    bool repaired = true;
    for (const Game& game : games) repaired = restore_version(game.id) && repaired;
    if (!repaired) message = "The game's version could not be put back. Restart the PS4, then reopen this app.";

    int chosen = choose_game(games, settings.title);
    bool picking = chosen < 0 && !games.empty();
    if (picking) message = "Fortnite was not found. Choose the game to patch.";
    else if (games.empty() && permitted && files_ready && pad >= 0) message = "No installed games were found.";

    View view;
    view.pick = chosen < 0 ? 0 : static_cast<size_t>(chosen);
    if (chosen < 0) view.focus = Item::game;

    std::string installed, wanted;
    const auto read_installed = [&] {
        installed.clear();
        if (chosen < 0) return;
        read_file(pak_path(games[chosen].id).c_str(), installed);
        // A game the player picked by hand may be Fortnite under another name.
        if (games[chosen].fortnite.empty()) games[chosen].fortnite = read_fortnite_version(games[chosen]);
    };
    read_installed();
    bool changed = true, confirm_version = false, confirm_delete = false, typing_name = false;
    size_t typing_host = 0;
    int redraw = 2;  // Frames left to redraw: there are two screen buffers
    unsigned int last_buttons = 0;
    ConnectionTest test;

    // The last game patch update is kept, so it still works without internet.
    Update update;
    if (read_file(saved_update, saved)) read_update(saved, update);
    auto& updater = *new Updater;
    bool asked = false, saved_package = false;
    int percent = -1;
    updater.check();
    const auto build = [&] {
        const Host& target = settings.hosts[settings.selected];
        const bool is_41 = chosen >= 0 && games[chosen].is_tested();
        std::vector<PakFile> files;
        if (files_ready) files = is_41 ? patched_files(game_files, target, settings.checkout, console_kind()) : any_version_files(target, console_kind());
        add_settings(files, update, chosen < 0 ? "" : games[chosen].fortnite, target);
        return build_pak(files);
    };

    const auto apply = [&] {
        const Host& target = settings.hosts[settings.selected];
        const std::string backend = "http://" + target.address + ":" + std::to_string(target.port);
        return apply_patch(wanted, plugin, games[chosen].id, games[chosen].is_tested() && uses_checkout(target, settings.checkout) ? backend : "");
    };

    int until_check = 0;  // Frames

    for (;;) {
        // The switch can be changed in GoldHEN's menu while this app is open.
        if (until_check-- == 0) {
            until_check = 60;
            const bool now = plugin_loader_on();
            if (now != loader_on) {
                loader_on = now;
                message = now ? "GoldHEN's Plugins Loader is on." : loader_off;
                redraw = 2;
            }
        }
        Host& host = settings.hosts[settings.selected];
        OrbisPadData input{};
        unsigned int pressed = 0;
        if (pad >= 0 && scePadReadState(pad, &input) == 0 && input.connected) {
            pressed = input.buttons & ~last_buttons;
            last_buttons = input.buttons;
        } else {
            last_buttons = 0;
        }
        std::string typed;
        const Keyboard::State keys = keyboard.update(typed);
        const bool on_page = page.is_open();
        if (keys != Keyboard::State::closed || on_page) pressed = 0;  // These button presses belong to the keyboard or web page
        if (keys == Keyboard::State::accepted) {
            Host& edited = settings.hosts[typing_host];
            changed = typing_name ? rename_host(typed, edited) : read_address(typed, edited);
            message = typing_name ? changed ? "Name saved." : "A host needs a name."
                    : !changed ? "That address is not valid. Use the form 192.168.1.2:5595."
                    : typing_host == settings.selected ? "Address saved. Apply or press Play to use it." : "Address saved.";
        }
        const bool up = pressed & ORBIS_PAD_BUTTON_UP, down = pressed & ORBIS_PAD_BUTTON_DOWN;
        const bool left = pressed & ORBIS_PAD_BUTTON_LEFT, right = pressed & ORBIS_PAD_BUTTON_RIGHT;
        const bool confirm = pressed & ORBIS_PAD_BUTTON_CROSS, back = pressed & ORBIS_PAD_BUTTON_CIRCLE;

        // Some actions explain themselves first and go ahead on a second press.
        const bool confirming = confirm_version, deleting = confirm_delete;
        if (pressed) {
            confirm_version = confirm_delete = false;
            redraw = 2;
        }

        if (picking) {
            const size_t count = games.size(), page = games_per_page;
            size_t& pick = view.pick;
            if (up || down) pick = (pick + (up ? count - 1 : 1)) % count;
            if (left || right) pick = left ? (pick < page ? 0 : pick - page) : std::min(pick + page, count - 1);
            if (confirm) {
                chosen = static_cast<int>(pick);
                settings.title = games[pick].id;
                read_installed();
                message = "Game selected. Choose a host, then press Play.";
                view.focus = Item::host;
                picking = false;
                changed = true;
            } else if (back && chosen >= 0) {
                picking = false;
            }
        } else if (!view.edit.empty()) {
            std::string& edit = view.edit;
            size_t& cursor = view.cursor;
            if (left || right) {
                do cursor = (cursor + (right ? 1 : edit.size() - 1)) % edit.size();
                while (edit[cursor] == '.' || edit[cursor] == ':');
            }
            if (up || down) edit[cursor] = static_cast<char>('0' + (edit[cursor] - '0' + (up ? 1 : 9)) % 10);
            if (back) {
                edit.clear();
            } else if (confirm && finish_edit(edit, host)) {
                edit.clear();
                changed = true;
                message = "Address saved. Apply or press Play to use it.";
            } else if (confirm) {
                message = "Each address part must be 0 to 255, and the port 1 to 65535.";
            }
        } else if (pressed & (ORBIS_PAD_BUTTON_L1 | ORBIS_PAD_BUTTON_R1)) {
            constexpr Item pages[] = {Item::host, Item::hosts, Item::admin, Item::backend};
            const int page = view.on_hosts() ? 1 : view.on_admin() ? 2 : view.extra() ? 3 : 0;
            view.focus = pages[(page + (pressed & ORBIS_PAD_BUTTON_R1 ? 1 : 3)) % 4];
            view.host_pick = settings.selected;
        } else if (view.on_hosts()) {
            size_t& pick = view.host_pick;
            const size_t count = settings.hosts.size();
            const bool on_host = pick < count;
            const auto type_name = [&] {
                typing_name = true;
                typing_host = pick;
                return keyboard.open(user, "Host name", settings.hosts[pick].name, true);
            };
            if (up || down) {
                pick = (pick + (up ? count : 1)) % (count + 1);
            } else if (confirm && !on_host) {
                if (!add_host(settings)) {
                    message = "The list is full. Delete a host first.";
                } else {
                    changed = true;
                    message = "Host added. Press Triangle to set its address.";
                    type_name();
                }
            } else if (!on_host) {
                // The other buttons need a host
            } else if (confirm) {
                settings.selected = pick;
                changed = true;
                message = "Now using " + settings.hosts[pick].name + ". Apply or press Play to use it.";
            } else if (pressed & ORBIS_PAD_BUTTON_SQUARE) {
                if (!type_name()) message = "The PS4's keyboard could not be opened.";
            } else if (pressed & ORBIS_PAD_BUTTON_TRIANGLE) {
                const Host& target = settings.hosts[pick];
                typing_name = false;
                typing_host = pick;
                if (!keyboard.open(user, "Backend IP and port", target.address + ":" + std::to_string(target.port)))
                    message = "The PS4's keyboard could not be opened. Choose this host, then change its address on Home.";
            } else if (pressed & ORBIS_PAD_BUTTON_OPTIONS) {
                const std::string name = settings.hosts[pick].name;
                if (count < 2) {
                    message = "The last host cannot be deleted. Rename it or change its address instead.";
                } else if (!deleting) {
                    message = "Press Options again to delete " + name + ".";
                    confirm_delete = true;
                } else if (delete_host(settings, pick)) {
                    changed = true;
                    pick = std::min(pick, settings.hosts.size() - 1);
                    message = "Deleted " + name + ".";
                }
            }
        } else if (view.focus == Item::updates && (left || right || confirm)) {
            if (confirm && !updater.busy()) {
                asked = true;
                const bool newer = update.app > app_version;
                message = newer ? "Downloading Core-PS4 " + shown_version(update.app) + "..." : "Checking for updates...";
                if (newer) updater.download(update);
                else updater.check();
            }
        } else if (view.focus == Item::checkout && (left || right || confirm)) {
            settings.checkout = !settings.checkout;
            changed = true;
            message = !settings.checkout ? "Checkout page off. Apply or press Play to use it."
                    : host.backend == Backend::core ? "Checkout page on. Apply or press Play to use it." : "Only Core has a checkout page. This host uses another backend.";
        } else if (view.on_admin()) {
            if (left || right) {
                const size_t count = settings.hosts.size();
                settings.selected = (settings.selected + (left ? count - 1 : 1)) % count;
                changed = true;
            }
            if (confirm) page_address = "http://" + host.address + ":" + std::to_string(host.port) + "/admin/console";
            if (!confirm) {
                // Only X opens it
            } else if (host.backend != Backend::core) {
                message = "Only Core has this admin panel.";
            } else {
                message = page.open(web_pages, user, page_address.c_str()) ? "Admin panel opened. Close its window to come back."
                    : "The PS4's web page window could not be opened. Use the PS4's browser: " + page_address;
            }
        } else if (view.extra() && (left || right || confirm)) {
            host.backend = static_cast<Backend>((static_cast<int>(host.backend) + (left ? 2 : 1)) % 3);
            changed = true;
        } else if (!confirm) {
            view.focus = move(view.focus, up, down, left, right);
        } else if (view.focus == Item::game) {
            picking = !games.empty();
            view.pick = chosen < 0 ? 0 : static_cast<size_t>(chosen);
        } else if (view.focus == Item::host) {
            settings.selected = (settings.selected + 1) % settings.hosts.size();
            changed = true;
        } else if (view.focus == Item::address) {
            typing_name = false;
            typing_host = settings.selected;
            if (!keyboard.open(user, "Backend IP and port", host.address + ":" + std::to_string(host.port))) {
                view.edit = edit_text(host);
                view.cursor = 0;
            }
        } else if (view.focus == Item::test) {
            if (!test.busy()) {
                message = "Testing " + host.address + ":" + std::to_string(host.port) + "...";
                test.start(host);
            }
        } else if (chosen < 0) {
            message = "Choose a game first.";
        } else if (view.focus == Item::purge) {
            message = remove_patch(games[chosen].id).message;
            read_installed();
        } else if (!games[chosen].is_tested() && !confirming) {
            message = games[chosen].fortnite.empty() ? "Could not tell which Fortnite version this is. Press X again to patch it anyway."
                : "Only 4.1 has been tried so far. Press X again to patch Fortnite " + games[chosen].fortnite + ".";
            confirm_version = true;
        } else {  // Apply or Play
            const std::string& id = games[chosen].id;
            const Result result = apply();
            message = result.message;
            read_installed();
            if (result.ok && !goldhen) message = "Applied, but GoldHEN is not running. Load it, then open Fortnite.";
            else if (result.ok && view.focus == Item::play) message = launch_game(launch_service, id);
        }
        if (changed) {
            changed = false;
            redraw = 2;
            wanted = build();
            if (!write_file(settings_path, write_settings(settings))) message = "Your choices could not be saved.";
        }
        test.take(message);
        bool ok = false, was_download = false;
        Update latest;
        if (updater.take(ok, was_download, latest, message)) {
            redraw = 2;
            if (was_download) {
                saved_package = ok;
            } else if (!ok) {
                if (asked) message = "Could not check for updates. Is the PS4 online?";
            } else {
                const bool new_pack = latest.pack > update.pack;
                // Never go back to something older than what we have
                if (latest.pack >= update.pack && latest.app >= update.app) update = latest;
                if (new_pack && update.pack == latest.pack) {
                    const bool ours = !installed.empty() && installed == wanted;
                    wanted = build();
                    message = "Game patch update " + std::to_string(update.pack) + " is ready. Apply or press Play to use it.";
                    if (ours && installed != wanted && apply().ok) {
                        read_installed();
                        message = "Game patch update " + std::to_string(update.pack) + " was installed over the old one.";
                    }
                } else if (asked) {
                    message = "You have the latest version.";
                }
                if (update.app > app_version) message = "Core-PS4 " + shown_version(update.app) + " is out. Get it in Extra settings, under Updates.";
            }
        }
        if (updater.percent() != percent) {
            percent = updater.percent();
            redraw = 2;
        }
        if (view.activity.empty() || view.activity.back() != message) {
            view.activity.push_back(message);
            if (view.activity.size() > 4) view.activity.erase(view.activity.begin());
            redraw = 2;
        }

        if (redraw > 0) {
            if (redraw == 2) {
                view.game = chosen < 0 ? Game{} : games[chosen];
                view.host = settings.hosts[settings.selected];
                view.hosts = &settings.hosts;
                view.selected = settings.selected;
                view.patch = installed.empty() ? Patch::none : installed == wanted ? Patch::current : Patch::outdated;
                view.goldhen = goldhen;
                view.loader_on = loader_on;
                view.checkout = settings.checkout;
                const bool newer = update.app > app_version;
                view.updates = newer ? "Core-PS4 " + shown_version(update.app) + " is available" : "App " + shown_version(app_version) + ", game patch update " + std::to_string(update.pack);
                view.updates_button = percent >= 0 ? std::to_string(percent) + "%" : newer ? saved_package ? "Try again" : "Update" : "Check now";
                view.list = picking ? &games : nullptr;
                screen.draw(view);
            }
            screen.canvas.present(scene);
            --redraw;
        }
        show(scene, frame);
    }
}
