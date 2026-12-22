// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Tom Water Hill
#pragma once

// The one place that turns a logical name of a reference recording (<board>/<game>/<kind>) into a folder below
// CHIPESTRA_REFERENCE_DIR. The table is the text file reference_layout.txt next to this header (shared with
// tools/reference_paths.py): each line is "<logical name> <folder below the reference directory>", '#' starts a comment.
// A logical name is the segments board/game/kind joined with '/' (an empty game is left out). A line applies to every
// path that starts with its logical name (the longest line wins). Names without a line stand for themselves, and when the
// folder of a line does not exist the folder <board>/<game>/<kind> itself is tried.

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

// The value of CHIPESTRA_REFERENCE_DIR, or nothing when it is unset or empty.
inline std::optional<std::filesystem::path> ReferenceRoot() {
    std::string value;
#if defined(_MSC_VER)
    char* buffer = nullptr;
    std::size_t size = 0;
    if (_dupenv_s(&buffer, &size, "CHIPESTRA_REFERENCE_DIR") == 0 && buffer != nullptr) {
        value = buffer;
        std::free(buffer);
    }
#else
    const char* v = std::getenv("CHIPESTRA_REFERENCE_DIR");
    if (v != nullptr) value = v;
#endif
    if (value.empty()) return std::nullopt;
    return std::filesystem::path(value);
}

namespace reference_paths_detail {

inline std::string Trim(const std::string& s) {
    const std::size_t first = s.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    return s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

// "a//b/" -> "a/b" (separators '/' and '\').
inline std::string Normalize(std::string_view text) {
    std::string out;
    std::size_t i = 0;
    while (i <= text.size()) {
        std::size_t j = i;
        while (j < text.size() && text[j] != '/' && text[j] != '\\') ++j;
        if (j > i) {
            if (!out.empty()) out += '/';
            out.append(text.substr(i, j - i));
        }
        i = j + 1;
    }
    return out;
}

inline std::filesystem::path LayoutFile() {
    std::error_code ec;
    const std::filesystem::path beside = std::filesystem::path(__FILE__).parent_path() / "reference_layout.txt";
    if (std::filesystem::exists(beside, ec)) return beside;
    std::filesystem::path dir = std::filesystem::current_path(ec);
    for (int depth = 0; depth < 8 && !dir.empty(); ++depth) {
        const std::filesystem::path candidate = dir / "src" / "Chipestra.Native" / "tests" / "reference_layout.txt";
        if (std::filesystem::exists(candidate, ec)) return candidate;
        if (!dir.has_parent_path() || dir.parent_path() == dir) break;
        dir = dir.parent_path();
    }
    return {};
}

inline const std::map<std::string, std::string>& Table() {
    static const std::map<std::string, std::string> table = [] {
        std::map<std::string, std::string> t;
        const std::filesystem::path file = LayoutFile();
        if (file.empty()) return t;
        std::ifstream in(file);
        std::string line;
        while (std::getline(in, line)) {
            const std::size_t hash = line.find('#');
            if (hash != std::string::npos) line.erase(hash);
            line = Trim(line);
            if (line.empty()) continue;
            const std::size_t space = line.find_first_of(" \t");
            if (space == std::string::npos) continue;
            t[Normalize(line.substr(0, space))] = Normalize(Trim(line.substr(space)));
        }
        return t;
    }();
    return table;
}

}  // namespace reference_paths_detail

// The path of `logical` ("board/game/kind" or "board/game/kind/file...") below CHIPESTRA_REFERENCE_DIR, or an empty path when
// the variable is not set. Where the data lives is decided by reference_layout.txt; when neither the table's folder nor the
// logical folder exists, the table's (or else the logical) path is returned so that messages name the expected place.
inline std::filesystem::path ReferencePath(std::string_view logical) {
    const auto root = ReferenceRoot();
    if (!root) return {};
    const std::string name = reference_paths_detail::Normalize(logical);
    const auto& table = reference_paths_detail::Table();
    std::string mapped;
    std::string prefix = name;
    for (;;) {
        const auto it = table.find(prefix);
        if (it != table.end()) {
            mapped = it->second + name.substr(prefix.size());
            break;
        }
        const std::size_t slash = prefix.find_last_of('/');
        if (slash == std::string::npos) break;
        prefix.erase(slash);
    }
    std::error_code ec;
    if (!mapped.empty() && std::filesystem::exists(*root / mapped, ec)) return *root / mapped;
    if (std::filesystem::exists(*root / name, ec)) return *root / name;
    return *root / (mapped.empty() ? name : mapped);
}

// The folder of the recordings of one kind ("real_game", "mamewav", "snap", "out", ...) of one game of a board. `game` may
// be empty for a board that has no folder per game. Empty path when CHIPESTRA_REFERENCE_DIR is not set.
inline std::filesystem::path ReferenceFolder(std::string_view board, std::string_view game, std::string_view kind) {
    std::string logical(board);
    logical += '/';
    logical += game;
    logical += '/';
    logical += kind;
    return ReferencePath(logical);
}

struct ResolvedReferenceFolder {
    std::filesystem::path folder;  // empty when CHIPESTRA_REFERENCE_DIR is not set
    bool exists = false;
};

inline ResolvedReferenceFolder ResolveReferenceFolder(std::string_view board, std::string_view game, std::string_view kind) {
    ResolvedReferenceFolder result;
    result.folder = ReferenceFolder(board, game, kind);
    std::error_code ec;
    result.exists = !result.folder.empty() && std::filesystem::is_directory(result.folder, ec);
    return result;
}
