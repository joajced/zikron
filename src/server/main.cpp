#include <drogon/drogon.h>
#include <trantor/net/EventLoopThread.h>
#include <zikron/server/ApiController.hpp>
#include <zikron/server/ServerConfig.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

int main(int argc, char* argv[]) {
  try {
    if (argc > 2 || (argc > 1 && std::string_view{argv[1]} == "--help")) {
      std::println("Usage: zikron_server [port]");
      return argc > 2 ? 1 : 0;
    }
    unsigned port{8080};
    if (argc > 1) {
      const std::string_view text{argv[1]};
      const auto [end, result] = std::from_chars(text.data(), text.data() + text.size(), port);
      if (result != std::errc{} || end != text.data() + text.size() || port == 0 || port > 65535) {
        throw std::invalid_argument{"Port must be between 1 and 65535"};
      }
    }
    const auto webRoot = std::filesystem::read_symlink("/proc/self/exe").parent_path()
      / zikron::server::config::webDirectory;
    if (!std::filesystem::is_regular_file(webRoot / "index.html")) {
      throw std::runtime_error{"Frontend assets are missing. Build zikron_server and keep web-dist beside it."};
    }

    zikron::persistence::SqliteDatabase database{zikron::server::config::databasePath};
    zikron::persistence::CardRepository cardRepository{database};
    zikron::persistence::DeckRepository deckRepository{database};
    zikron::persistence::CardTypeRepository cardTypeRepository{database};
    zikron::cards::CardService cardService{cardRepository, cardTypeRepository};
    zikron::decks::DeckService deckService{deckRepository};
    zikron::cards::CardTypeService cardTypeService{cardTypeRepository};

    // Stop the worker before the services and their persistence leave scope.
    trantor::EventLoopThread worker;
    worker.run();
    auto controller = std::make_shared<zikron::server::ApiController>(
      cardService, deckService, cardTypeService, *worker.getLoop());
    drogon::app().registerController(controller);
    drogon::app().setLogLevel(trantor::Logger::kWarn);
    drogon::app().setClientMaxBodySize(64 * 1024);
    drogon::app().setDocumentRoot(webRoot.string());
    drogon::app().setUploadPath(std::filesystem::absolute(zikron::server::config::uploadPath).string());
    drogon::app().addListener("127.0.0.1", static_cast<std::uint16_t>(port));
    drogon::app().setThreadNum(1);
    drogon::app().setFileTypes({"html", "js", "css", "woff2"});
    drogon::app().setImplicitPageEnable(false);
    std::println("Zikron HTTP server: http://127.0.0.1:{}", port);
    drogon::app().run();
  } catch (const std::exception& exception) {
    std::println(stderr, "Cannot start Zikron: {}", exception.what());
    return 1;
  }
}
