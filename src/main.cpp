#include <drogon/drogon.h>
#include <trantor/net/EventLoopThread.h>
#include <zikron/ApiController.hpp>
#include <zikron/persistence/SqliteDatabase.hpp>

namespace {

constexpr char databasePath[]{"data/zikron.sqlite3"};
constexpr char uploadPath[]{"data/uploads"};
constexpr char frontendDirectory[]{"frontend-dist"};

}

int main(int argc, char* argv[]) {
  try {
    if (argc == 2 && std::string_view{argv[1]} == "--version") {
      std::println("Zikron {}", ZIKRON_VERSION);
      return 0;
    }

    if (argc > 2 || (argc > 1 && std::string_view{argv[1]} == "--help")) {
      std::println("Usage: zikron [port | --version | --help]");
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

    const auto frontendRoot{std::filesystem::read_symlink("/proc/self/exe").parent_path() / frontendDirectory};
    if (!std::filesystem::is_regular_file(frontendRoot / "index.html")) {
      throw std::runtime_error{"Frontend assets are missing. Build zikron and keep frontend-dist beside it."};
    }

    /* Repositories */
    zikron::persistence::SqliteDatabase database{databasePath};
    zikron::persistence::CardRepository cardRepository{database};
    zikron::persistence::DeckRepository deckRepository{database};
    zikron::persistence::CardTypeRepository cardTypeRepository{database};
    zikron::persistence::ReviewHistoryRepository reviewHistoryRepository{database};

    /* Services */
    zikron::cards::CardService cardService{cardRepository, cardTypeRepository};
    zikron::decks::DeckService deckService{deckRepository};
    zikron::cards::CardTypeService cardTypeService{cardTypeRepository};
    zikron::review::ReviewService reviewService{cardService, deckService, reviewHistoryRepository, database}; // TODO: Instantiate ReviewService once per review session instead

    trantor::EventLoopThread worker;
    worker.run();
    auto controller{std::make_shared<zikron::ApiController>(
      cardService,
      cardTypeService,
      deckService,
      reviewService,
      *worker.getLoop())
    };

    drogon::app().registerController(controller);
    drogon::app().setLogLevel(trantor::Logger::kWarn);
    drogon::app().setClientMaxBodySize(64 * 1024);
    drogon::app().setDocumentRoot(frontendRoot.string());
    drogon::app().setUploadPath(std::filesystem::absolute(uploadPath).string());
    drogon::app().addListener("127.0.0.1", static_cast<std::uint16_t>(port));
    drogon::app().setThreadNum(1);
    drogon::app().setFileTypes({"html", "js", "css", "woff2", "svg"});
    drogon::app().setImplicitPageEnable(false);
    std::println("Zikron {}: http://127.0.0.1:{}", ZIKRON_VERSION, port);
    drogon::app().run();
  } catch (const std::exception& exception) {
    std::println(stderr, "Cannot start Zikron: {}", exception.what());
    return 1;
  }
}
