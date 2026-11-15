#include <drogon/drogon.h>
#include <zikron/server/ApiController.hpp>

int main(int argc, char* argv[]) {
  try {
    if (argc > 3 || (argc > 1 && std::string_view{argv[1]} == "--help")) {
      std::println("Usage: zikron_server [database-path] [port]");
      return argc > 3 ? 1 : 0;
    }
    const std::filesystem::path databasePath = argc > 1 ? argv[1] : "data/zikron.sqlite3";
    unsigned port{8080};
    if (argc > 2) {
      const std::string_view text{argv[2]};
      const auto [end, result] = std::from_chars(text.data(), text.data() + text.size(), port);
      if (result != std::errc{} || end != text.data() + text.size() || port == 0 || port > 65535) {
        throw std::invalid_argument{"Port must be between 1 and 65535"};
      }
    }
    auto controller = std::make_shared<zikron::server::ApiController>(databasePath);
    drogon::app().registerController(controller);
    drogon::app().setLogLevel(trantor::Logger::kWarn);
    drogon::app().setClientMaxBodySize(64 * 1024);
    drogon::app().setUploadPath((databasePath.parent_path() / "uploads").string());
    drogon::app().addListener("127.0.0.1", static_cast<std::uint16_t>(port));
    drogon::app().setThreadNum(1);
    drogon::app().setFileTypes({});
    drogon::app().setImplicitPageEnable(false);
    std::println("Zikron HTTP server: http://127.0.0.1:{}", port);
    drogon::app().run();
  } catch (const std::exception& exception) {
    std::println(stderr, "Cannot start Zikron: {}", exception.what());
    return 1;
  }
}
