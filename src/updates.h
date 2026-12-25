#pragma once
// Puts back the version of a game in the PS4's app list (app.db, an SQLite file). v02.01 and v1.00 recorded 99.99 there to
// block updates, but the PS4 compares it with the game's own version at every start and reports corrupted data.
// The new text has the same length, so nothing moves.

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace core {

constexpr const char* blocked_version = "99.99";

using Edits = std::vector<std::pair<size_t, std::string>>;  // Position in the file, new bytes

// True if the file next to app.db shows that the PS4 is partway through a change.
inline bool change_in_progress(const std::string& journal) { return journal.compare(0, 4, "\xD9\xD5\x05\xF9") == 0; }

// Reads just enough of the SQLite format to find rows in use. The file also holds leftovers of old rows, which must be skipped.
class AppList {
public:
    explicit AppList(const std::string& file) : db(file) {
        // Bytes 18 and 19 are 1 for the plain file format. The other one keeps recent changes in a second file.
        if (db.size() < 512 || db.compare(0, 16, std::string("SQLite format 3\0", 16)) != 0 || db[18] != 1 || db[19] != 1) return;
        page_size = number(16, 2) == 1 ? 65536 : number(16, 2);
    }

    // Position of the version text recorded for a game, or 0 if it is not there.
    size_t version_position(const std::string& id) const {
        if (page_size < 512) return 0;
        size_t root = 0, found = 0;
        // The first page lists the tables: type, name, table name, first page, definition.
        visit(1, [&](size_t row) {
            const std::vector<Column> columns = read_row(row);
            if (columns.size() == 5 && text(columns[0]) == "table" && text(columns[1]) == "tbl_appinfo" && columns[3].size <= 4)
                root = number(columns[3].at, columns[3].size);
        });
        if (root) visit(root, [&](size_t row) {
            const std::vector<Column> columns = read_row(row);
            if (columns.size() == 3 && text(columns[0]) == id && text(columns[1]) == "APP_VER" && columns[2].size == 5) found = columns[2].at;
        });
        return found;
    }

private:
    struct Column { size_t at, size; };

    // Reads past the end give 0.
    size_t byte(size_t at) const { return at < db.size() ? static_cast<uint8_t>(db[at]) : 0; }
    size_t number(size_t at, size_t bytes) const {
        size_t value = 0;
        while (bytes--) value = value << 8 | byte(at++);
        return value;
    }
    // Seven bits per byte; the top bit means another byte follows.
    size_t variable(size_t& at) const {
        size_t value = 0;
        for (int i = 0; i < 9; ++i) {
            const size_t next = byte(at++);
            value = value << 7 | (next & 0x7F);
            if (next < 0x80) break;
        }
        return value;
    }
    std::string text(const Column& column) const { return db.substr(column.at, column.size); }

    std::vector<Column> read_row(size_t at) const {
        constexpr size_t number_sizes[] = {0, 1, 2, 3, 4, 6, 8, 8, 0, 0, 0, 0};
        std::vector<Column> columns;
        const size_t start = at, header = variable(at);
        size_t data = start + header;
        while (at < start + header && columns.size() < 8) {
            const size_t kind = variable(at), size = kind < 12 ? number_sizes[kind] : (kind - 12) / 2;
            if (data > db.size() || size > db.size() - data) break;
            columns.push_back({data, size});
            data += size;
        }
        return columns;
    }

    // Calls use(position) for every row of a table.
    template <class Use> void visit(size_t page, const Use& use) const {
        if (page == 0 || page > db.size() / page_size || pages_left == 0) return;
        --pages_left;
        const size_t start = (page - 1) * page_size, header = start + (page == 1 ? 100 : 0), kind = byte(header);
        if (kind != 13 && kind != 5) return;  // 13 holds rows, 5 points to more pages
        const size_t count = number(header + 3, 2), list = header + (kind == 5 ? 12 : 8);
        for (size_t i = 0; i < count; ++i) {
            size_t at = start + number(list + 2 * i, 2);
            if (kind == 5) {
                visit(number(at, 4), use);
            } else {
                variable(at);  // Row size
                variable(at);  // Row number
                use(at);
            }
        }
        if (kind == 5) visit(number(header + 8, 4), use);
    }

    const std::string& db;
    size_t page_size = 0;
    mutable size_t pages_left = 4096;  // Stops a damaged file from sending us round in circles
};

// Finds the edits that change the recorded version of one game. "before" receives the version recorded now.
// Returns no edits if that is already the version, or if the file is not what we expect.
inline Edits version_edits(const std::string& db, const std::string& id, const std::string& version, std::string& before) {
    before.clear();
    const size_t at = AppList(db).version_position(id);
    if (at == 0 || version.size() != 5 || db[at + 2] != '.') return {};
    before = db.substr(at, 5);
    if (before == version) return {};
    // Raise the file's change counter, kept in two places, so the PS4 rereads the file instead of using its copy.
    uint32_t counter = 0;
    for (int i = 24; i < 28; ++i) counter = counter << 8 | static_cast<uint8_t>(db[i]);
    ++counter;
    std::string bytes;
    for (int shift = 24; shift >= 0; shift -= 8) bytes += static_cast<char>(counter >> shift);
    return {{at, version}, {24, bytes}, {92, bytes}};
}

}  // namespace core
