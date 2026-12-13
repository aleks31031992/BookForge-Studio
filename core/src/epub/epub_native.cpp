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

bool has_root(const std::string& bytes, const char* name, const char* ns) {
    std::vector<xml::CollectedError> errors;
    const std::unique_ptr<xmlDoc, DocDeleter> doc(
        xml::parse_memory(bytes, nullptr, nullptr, errors));
    if (!doc) {
        return false;
    }
    const auto* root = xmlDocGetRootElement(doc.get());
    return root != nullptr && root->ns != nullptr &&
           xmlStrEqual(root->name, reinterpret_cast<const xmlChar*>(name)) != 0 &&
           xmlStrEqual(root->ns->href, reinterpret_cast<const xmlChar*>(ns)) != 0;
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

void NativeBook::replace_text(const std::string& name, std::string bytes) {
    auto& old = payloads_.at(name);
    const auto filename = folded_name(name);
    if (name == package_path_ || filename.starts_with("meta-inf/") ||
        bytes.size() > kMaxSnapshotBytes - (bytes_ - old.size())) {
        throw std::invalid_argument("resource cannot be replaced");
    }
    if (filename.ends_with(".xhtml") || filename.ends_with(".html") ||
        filename.ends_with(".htm")) {
        if (!has_root(bytes, "html", "http://www.w3.org/1999/xhtml")) {
            throw std::invalid_argument("invalid XHTML resource");
        }
    } else if (filename.ends_with(".css")) {
        if (bytes.find('\0') != std::string::npos ||
            xmlCheckUTF8(reinterpret_cast<const xmlChar*>(bytes.c_str())) == 0) {
            throw std::invalid_argument("CSS must be UTF-8 without NUL bytes");
        }
    } else {
        throw std::invalid_argument("resource is not XHTML or CSS");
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
