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

}  // namespace core
