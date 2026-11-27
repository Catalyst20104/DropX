#include <drogon/drogon.h>
#include <filesystem>
#include <cstdlib>
#include <iostream>
#include "ApiController.h"

int main(int argc, char** argv) {
  try {
    auto projectRoot = std::filesystem::current_path();
    if (!std::filesystem::exists(projectRoot / "backend") && std::filesystem::exists(std::filesystem::absolute(argv[0]).parent_path().parent_path() / "backend")) {
      projectRoot = std::filesystem::absolute(argv[0]).parent_path().parent_path();
    }
    std::filesystem::current_path(projectRoot);

    const char* storageRoot = std::getenv("DROPX_STORAGE_ROOT");
    const char* portValue = std::getenv("DROPX_PORT");
    const int port = portValue ? std::atoi(portValue) : 8080;
    std::filesystem::create_directories(storageRoot ? storageRoot : "storage/uploads");

    Database database(storageRoot ? std::string(storageRoot) + "/../dropx.db" : "backend/storage/dropx.db");
    if (!database.initialize()) return 1;

    ApiController api(database);
    api.registerRoutes();
    drogon::app().addListener("0.0.0.0", port);
    drogon::app().setLogLevel(trantor::Logger::kInfo);
    drogon::app().run();
  } catch (const std::exception& error) {
    std::cerr << "Fatal error: " << error.what() << '\n';
    return 1;
  }
  return 0;
}
