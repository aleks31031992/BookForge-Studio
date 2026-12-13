#include "test_support.hpp"

#include <mfbe/epub.hpp>
#include <mfbe/epub_native.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace mfbe;

namespace {

constexpr auto kContainer =
    R"(<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container" version="1.0">)"
    R"(<rootfiles><rootfile full-path="EPUB/book.opf" media-type="application/oebps-package+xml"/>)"
    R"(</rootfiles></container>)";
constexpr auto kPage =
    R"(<html xmlns="http://www.w3.org/1999/xhtml"><head><title>Page</title></head>)"
    R"(<body><p id="one">Original</p></body></html>)";
constexpr auto kEdited =
    R"(<html xmlns="http://www.w3.org/1999/xhtml"><head><title>Page</title></head>)"
    R"(<body><h1 id="one">Edited</h1></body></html>)";

void make_book(const std::filesystem::path& path, std::string version) {
    epub::Writer writer(path);
    writer.add("META-INF/container.xml", kContainer);
    writer.add("EPUB/book.opf",
               R"(<package xmlns="http://www.idpf.org/2007/opf" version=")" + version +
                   R"("><metadata/><manifest><item id="p" href="page.xhtml" )"
                   R"(media-type="application/xhtml+xml"/></manifest><spine><itemref idref="p"/>)"
                   R"(</spine></package>)");
    writer.add("EPUB/page.xhtml", kPage);
    writer.add("EPUB/style.css", "p { color: black; }");
    writer.add("EPUB/nav.xhtml", kPage);
    writer.add("EPUB/opaque.bin", std::string("\0\xFF\0", 3));
    writer.commit();
}

}  // namespace

TEST_CASE("native EPUB: untouched resource bytes survive save-as", "[epub][native]") {
    const test::TempDir temp("epub-native-roundtrip");
    for (const auto* version : {"2.0", "3.0"}) {
        const auto original = temp.path() / "original.epub";
        const auto saved = temp.path() / "saved.epub";
        make_book(original, version);
        auto book = epub::NativeBook::load(original);
        CHECK(book.version() == version);
        CHECK(book.package_path() == "EPUB/book.opf");
        book.save_as(saved);
        const auto copy = epub::NativeBook::load(saved);
        CHECK(copy.entries() == book.entries());
        for (const auto& name : book.entries()) {
            CHECK(copy.read(name) == book.read(name));
        }
        book.replace_text("EPUB/page.xhtml", kEdited);
        book.replace_text("EPUB/style.css", "p { color: blue; }");
        book.save_as(saved);
        const auto edited = epub::NativeBook::load(saved);
        CHECK(edited.read("EPUB/page.xhtml") == kEdited);
        CHECK(edited.read("EPUB/style.css") == "p { color: blue; }");
        const auto source = epub::NativeBook::load(original);
        CHECK(source.read("EPUB/page.xhtml") == kPage);
        CHECK(source.read("EPUB/style.css") == "p { color: black; }");
        for (const auto& name : source.entries()) {
            if (name != "EPUB/page.xhtml" && name != "EPUB/style.css") {
                CHECK(edited.read(name) == source.read(name));
            }
        }
    }
}

TEST_CASE("native EPUB: rejected edits never modify the snapshot", "[epub][native]") {
    const test::TempDir temp("epub-native-reject");
    const auto path = temp.path() / "original.epub";
    make_book(path, "3.0");
    auto book = epub::NativeBook::load(path);
    CHECK_THROWS(book.replace_text("EPUB/page.xhtml", "<html>"));
    CHECK_THROWS(book.replace_text("EPUB/page.xhtml", "<html/>"));
    CHECK_THROWS(book.replace_text("EPUB/style.css", std::string("a\0b", 3)));
    CHECK_THROWS(book.replace_text("EPUB/style.css", std::string("\xFF", 1)));
    CHECK_THROWS(book.replace_text("EPUB/opaque.bin", "new"));
    CHECK_THROWS(book.replace_text("EPUB/book.opf", "<package/>"));
    CHECK_THROWS(book.replace_text("EPUB/missing.xhtml", kPage));
    CHECK(book.read("EPUB/page.xhtml") == kPage);
    CHECK(book.read("EPUB/style.css") == "p { color: black; }");
    CHECK_THROWS(book.read("../escape.txt"));
    CHECK_THROWS(book.save_as(temp.path() / "missing-folder" / "bad.epub"));
    CHECK(epub::NativeBook::load(path).read("EPUB/page.xhtml") == kPage);
}

TEST_CASE("native EPUB: unsafe or protected containers cannot be edited", "[epub][native]") {
    const auto fixture = test::fixtures_dir() / "epub";
    CHECK_THROWS(epub::NativeBook::load(fixture / "path-escape.epub"));
    CHECK_THROWS(epub::NativeBook::load(fixture / "drm-adept.epub"));
    CHECK_THROWS(epub::NativeBook::load(fixture / "password-zip.epub"));
}
