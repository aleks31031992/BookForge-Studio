// SPDX-License-Identifier: GPL-3.0-only
#include "xml/xml_security.hpp"

#include <mfbe/archive.hpp>
#include <mfbe/atomic_file.hpp>
#include <mfbe/epub.hpp>
#include <mfbe/epub_native.hpp>

#include <libxml/tree.h>

#include <algorithm>
#include <memory>
#include <stdexcept>
#include <unordered_set>
#include <utility>

namespace mfbe::epub {

namespace {

struct DocDeleter {
    void operator()(xmlDocPtr doc) const { xmlFreeDoc(doc); }
};

bool has_root(const std::string& bytes, const char* name, const char* ns, bool utf8 = false) {
    std::vector<xml::CollectedError> errors;
    const std::unique_ptr<xmlDoc, DocDeleter> doc(
        xml::parse_memory(bytes, nullptr, nullptr, errors));
    if (!doc) {
        return false;
    }
    if (utf8 && doc->encoding != nullptr) {
        const bool named_utf8 = xmlStrcasecmp(doc->encoding, BAD_CAST "UTF-8") == 0;
        const bool named_utf8_short = xmlStrcasecmp(doc->encoding, BAD_CAST "UTF8") == 0;
        if (!named_utf8 && !named_utf8_short) {
            return false;
        }
    }
    const auto* root = xmlDocGetRootElement(doc.get());
    return root != nullptr && root->ns != nullptr &&
           xmlStrEqual(root->name, reinterpret_cast<const xmlChar*>(name)) != 0 &&
           xmlStrEqual(root->ns->href, reinterpret_cast<const xmlChar*>(ns)) != 0;
}

bool utf8_text(const std::string& bytes) {
    return bytes.find('\0') == std::string::npos &&
           xmlCheckUTF8(reinterpret_cast<const xmlChar*>(bytes.c_str())) != 0;
}

bool css_charset_utf8(std::string_view bytes) {
    if (bytes.starts_with("\xEF\xBB\xBF")) {
        bytes.remove_prefix(3);
    }
    constexpr std::string_view prefix = "@charset \"";
    if (!bytes.starts_with(prefix)) {
        return true;
    }
    const auto end = bytes.find('"', prefix.size());
    if (end == std::string_view::npos) {
        return false;
    }
    const auto encoding = folded_name(bytes.substr(prefix.size(), end - prefix.size()));
    return encoding == "utf-8" || encoding == "utf8";
}

bool xhtml_name(const std::string& filename) {
    const bool html = filename.ends_with(".html") || filename.ends_with(".htm");
    return html || filename.ends_with(".xhtml");
}

}  // namespace

NativeBook NativeBook::load(const std::filesystem::path& path) {
    Limits limits;
    limits.max_unpacked_bytes = kMaxSnapshotBytes;
    const auto source = open(path, limits);
    if (!source.outside.empty()) {
        throw std::invalid_argument("unsafe EPUB entry path");
    }
    NativeBook book;
    book.version_ = source.version;
    book.package_path_ = source.package_path;
    std::unordered_set<std::string> names;
    for (const auto& entry : source.entries) {
        const auto folded = folded_name(entry.name);
        if (!valid_name(entry.name) || !names.insert(folded).second) {
            throw std::invalid_argument("invalid or ambiguous EPUB entry name");
        }
        if (folded == "meta-inf/signatures.xml") {
            throw std::invalid_argument("signed EPUB cannot be edited");
        }
        if (entry.size > kMaxSnapshotBytes - book.bytes_) {
            throw std::invalid_argument("native EPUB snapshot exceeds size limit");
        }
        auto bytes = epub::read(source, entry.name, limits);
        if (bytes.size() != entry.size) {
            throw std::invalid_argument("incorrect EPUB entry size");
        }
        book.bytes_ += bytes.size();
        book.entries_.push_back(entry.name);
        book.payloads_.emplace(entry.name, std::move(bytes));
    }
    if (book.read("mimetype") != "application/epub+zip" ||
        !has_root(book.read(book.package_path_), "package", "http://www.idpf.org/2007/opf")) {
        throw std::invalid_argument("invalid EPUB package");
    }
    // The writer always emits mimetype first. Keep the other resources in source order.
    const auto mime = std::find(book.entries_.begin(), book.entries_.end(), "mimetype");
    std::rotate(book.entries_.begin(), mime, mime + 1);
    return book;
}

const std::string& NativeBook::read(const std::string& name) const {
    return payloads_.at(name);
}

bool NativeBook::editable(const std::string& name) const {
    const auto it = payloads_.find(name);
    const auto filename = folded_name(name);
    if (it == payloads_.end() || name == package_path_ || filename.starts_with("meta-inf/")) {
        return false;
    }
    const bool is_text = xhtml_name(filename) || filename.ends_with(".css");
    return is_text && it->second.size() <= kMaxEditorTextBytes && utf8_text(it->second);
}

const std::string& NativeBook::text_for_edit(const std::string& name) const {
    if (!editable(name)) {
        throw std::invalid_argument("resource is not editable UTF-8 text");
    }
    return read(name);
}

void NativeBook::replace_text(const std::string& name, std::string bytes) {
    auto& old = payloads_.at(name);
    const auto filename = folded_name(name);
    if (!editable(name) || bytes.size() > kMaxEditorTextBytes || !utf8_text(bytes) ||
        bytes.size() > kMaxSnapshotBytes - (bytes_ - old.size())) {
        throw std::invalid_argument("resource cannot be replaced");
    }
    if (xhtml_name(filename)) {
        if (!has_root(bytes, "html", "http://www.w3.org/1999/xhtml", true)) {
            throw std::invalid_argument("invalid XHTML resource");
        }
    } else if (!css_charset_utf8(bytes)) {
        throw std::invalid_argument("CSS encoding must be UTF-8");
    }
    bytes_ = bytes_ - old.size() + bytes.size();
    old = std::move(bytes);
}

std::uint64_t NativeBook::save_as(const std::filesystem::path& target) const {
    std::vector<archive::ZipEntry> entries;
    entries.reserve(entries_.size());
    for (const auto& name : entries_) {
        const auto& bytes = read(name);
        const bool mime = name == "mimetype";
        // Avoid producing a file that the reader itself refuses for a high compression ratio.
        // Large resources and already compressed images are stored, not deflated.
        const bool stored = mime || bytes.size() > Limits{}.ratio_floor_bytes ||
                            bytes.starts_with("\xFF\xD8\xFF") ||
                            bytes.starts_with("\x89PNG\r\n\x1A\n");
        entries.push_back({name, bytes, stored, mime});
    }
    const auto zip = archive::zip_entries(entries);
    atomic_file::write_atomic(target, zip);
    return zip.size();
}

}  // namespace mfbe::epub
