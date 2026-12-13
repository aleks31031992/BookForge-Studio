#include "test_support.hpp"
#include "ws_test_client.hpp"

#include <mfbe/core_server.hpp>
#include <mfbe/epub_native.hpp>
#include <mfbe/utf8_paths.hpp>

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace mfbe;
using nlohmann::json;

TEST_CASE("native EPUB RPC: edit safely, save a copy and close", "[epub][native][rpc]") {
    const test::TempDir data("native-epub-rpc");
    CoreServerOptions options;
    options.data_dir = platform::utf8_from_path(data.path());
    auto server = CoreServer::start(options);
    test::WsClient ws;
    REQUIRE(ws.open(server->port(), "/rpc?token=" + server->token()) == 101);

    const auto source = test::fixtures_dir() / "epub" / "epub-3.3.epub";
    const auto target = data.path() / "copy.epub";
    const auto response =
        ws.call("epub.native.open", {{"path", platform::utf8_from_path(source)}}, 20000);
    REQUIRE(response.contains("result"));
    const auto info = response["result"];
    const auto token = info["token"].get<std::string>();
    REQUIRE(info["version"] == "3.0");
    std::string name;
    for (const auto& entry : info["entries"]) {
        const auto candidate = entry["name"].get<std::string>();
        if (entry["editable"].get<bool>() && candidate.ends_with(".xhtml")) {
            name = candidate;
            break;
        }
    }
    REQUIRE_FALSE(name.empty());
    const json args{{"token", token}, {"name", name}};
    const auto before = ws.call("epub.native.read", args);
    REQUIRE(before.contains("result"));
    CHECK(ws.call("epub.native.read", {{"token", "wrong"}, {"name", name}}).contains("error"));
    CHECK(ws.call("epub.native.replace",
                  {{"token", token}, {"name", name}, {"text", "<html>"}})
              .contains("error"));
    CHECK(ws.call("epub.native.read", args)["result"] == before["result"]);
    const std::string edited =
        R"(<html xmlns="http://www.w3.org/1999/xhtml"><head><title>New</title></head>)"
        R"(<body><p>BookForge Studio</p></body></html>)";
    REQUIRE(ws.call("epub.native.replace",
                    {{"token", token}, {"name", name}, {"text", edited}})
                .contains("result"));
    CHECK(ws.call("epub.native.saveAs", {{"token", token}, {"path", platform::utf8_from_path(source)}})
              .contains("error"));
    REQUIRE(ws.call("epub.native.saveAs", {{"token", token}, {"path", platform::utf8_from_path(target)}},
                    20000)
                .contains("result"));
    CHECK(epub::NativeBook::load(target).read(name) == edited);
    CHECK(epub::NativeBook::load(source).read(name) ==
          before["result"]["text"].get<std::string>());
    REQUIRE(ws.call("epub.native.close", {{"token", token}}).contains("result"));
    CHECK(ws.call("epub.native.read", args).contains("error"));
}
