// SPDX-License-Identifier: GPL-3.0-only
// BookForge Studio native EPUB snapshot. No FB2 conversion, extraction, or rendering.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace mfbe::epub {

class NativeBook {
public:
    static constexpr std::uint64_t kMaxSnapshotBytes = 256ull << 20;

    static NativeBook load(const std::filesystem::path& path);

    const std::string& version() const { return version_; }
    const std::string& package_path() const { return package_path_; }
    const std::vector<std::string>& entries() const { return entries_; }

    const std::string& read(const std::string& name) const;
    static constexpr std::uint64_t kMaxEditorTextBytes = 2ull << 20;
    bool editable(const std::string& name) const;
    const std::string& text_for_edit(const std::string& name) const;
    // Replaces only an existing XHTML/HTML/CSS resource. Throws without changing data on failure.
    void replace_text(const std::string& name, std::string bytes);
    // Atomic output; every unmodified entry keeps its uncompressed bytes.
    std::uint64_t save_as(const std::filesystem::path& target) const;

private:
    NativeBook() = default;
    std::string version_;
    std::string package_path_;
    std::vector<std::string> entries_;
    std::unordered_map<std::string, std::string> payloads_;
    std::uint64_t bytes_ = 0;
};

}  // namespace mfbe::epub
