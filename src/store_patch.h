#pragma once
// The Store tab's V-Bucks packs on PS4. Shared by the plugin that runs inside Fortnite (plugin/coreps4.cpp) and the tests.
//
// PS4's Fortnite only looks for packs sold by the PlayStation Store. These changes make it use the packs the backend sells,
// as PC does, and buy them the way it buys any other shop item. They are made in the running game's memory, never to its files.

#include <cstddef>
#include <cstdint>

namespace core {

struct StoreEdit {
    uint32_t at;  // Distance from the start of the game's program
    uint32_t from, to;
};

// Fortnite 4.1 for PS4 (CL-4052178). A line whose values are equal is only checked.
constexpr StoreEdit store_edits[] = {
    {0x77646b8, 0x0043004d, 0x0043004d}, {0x77646bc, 0x00000050, 0x00000050},  // The text "MCP", Epic's own online service
    {0x1b39b4e, 0x05c48550, 0x05c2ab66},  // Store refresh: ask "MCP" for the packs, not "PS4"
    {0x1b3b1f5, 0x05c46ea9, 0x05c294bf},  // Store prices: the same
    {0x1b39c3b, 0x160, 0x110},            // Keep offers that have an Epic store ID, not a PlayStation one
    {0x1b39e42, 6, 1},                    // Ask as the Epic account, not the PSN one
    {0x1b3bc8e, 0x158, 0x108},            // Match prices to packs by the Epic store ID...
    {0x1b3bc96, 0x160, 0x110},            // ...and its length
    {0x1b4c614, 0x0113850f, 0x0113e990},  // Buying: always use the shop's own purchase, not the PlayStation Store's
};

enum class StorePatch { applied, wrong_game, failed };

// Checks every value first, so any other version of the game is left alone. If a write does not stick, all are undone.
// read(at, value) and write(at, value) return false if they could not.
template <typename Read, typename Write>
StorePatch patch_store(Read read, Write write) {
    for (const auto& edit : store_edits) {
        uint32_t now;
        if (!read(edit.at, now) || now != edit.from) return StorePatch::wrong_game;
    }
    bool ok = true;
    for (const auto& edit : store_edits) {
        uint32_t now;
        if (ok && edit.from != edit.to) ok = write(edit.at, edit.to) && read(edit.at, now) && now == edit.to;
    }
    if (ok) return StorePatch::applied;
    for (const auto& edit : store_edits)
        if (edit.from != edit.to) write(edit.at, edit.from);
    return StorePatch::failed;
}

// The checkout page. Buying now jumps over the PlayStation Store's code (the last line above). The first 14 bytes of that unused
// code become a jump to our plugin, which shows the page and then continues where the shop's own purchase begins.
constexpr uint32_t buying_at = 0x1b4c614, buying_unused = 0x1b4c61a, buying_continues = 0x1b4c72d;
constexpr uint32_t buying_direct = 0x0113e990, buying_with_page = 0x0000e990;

// The PS4's functions as Fortnite 4.1 calls them. Each of these is a jump, "ff 25".
struct GameFunctions {
    uint32_t load = 0x71b52c0, start_dialogs = 0x71b5810, first_user = 0x71b6060, initialize = 0x71b6e10, terminate = 0x71b6af0,
             open = 0x71b72e0, update = 0x71b7090, close = 0x71b7260;
};
constexpr GameFunctions game_functions;

// `target` is the plugin's code. Only for a game that patch_store has changed.
template <typename Read, typename Write>
StorePatch patch_checkout(Read read, Write write, uint64_t target) {
    const GameFunctions& f = game_functions;
    uint32_t now;
    const uint32_t called[] = {f.load, f.start_dialogs, f.first_user, f.initialize, f.terminate, f.open, f.update, f.close};
    for (const uint32_t at : called)
        if (!read(at, now) || (now & 0xffff) != 0x25ff) return StorePatch::wrong_game;
    const StoreEdit edits[] = {
        {buying_unused, 0x7b38058a, 0x000025ff},                                          // jmp [the next 8 bytes]
        {buying_unused + 4, 0xc084076b, static_cast<uint32_t>(target) << 16},
        {buying_unused + 8, 0x3a9d840f, static_cast<uint32_t>(target >> 16)},
        {buying_unused + 12, 0x8b480000, 0x8b480000u | static_cast<uint32_t>(target >> 48)},  // The upper half stays
        {buying_at, buying_direct, buying_with_page},                                     // Last, so the jump is complete before it is used
    };
    for (const auto& edit : edits) if (!read(edit.at, now) || now != edit.from) return StorePatch::wrong_game;
    bool ok = true;
    for (const auto& edit : edits) ok = ok && write(edit.at, edit.to) && read(edit.at, now) && now == edit.to;
    if (ok) return StorePatch::applied;
    for (int i = 4; i >= 0; --i) write(edits[i].at, edits[i].from);
    return StorePatch::failed;
}

}  // namespace core
