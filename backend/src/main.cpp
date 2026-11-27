#include <drogon/drogon.h>
#include <filesystem>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <chrono>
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

    const std::string databasePath = storageRoot ? std::string(storageRoot) + "/../dropx.db" : "backend/storage/dropx.db";
    Database database(databasePath);
    if (!database.initialize()) return 1;

    std::thread cleanupWorker([databasePath = databasePath, storageRoot]() {
      Database cleanupDb(databasePath);
      if (!cleanupDb.initialize()) return;
      auto root = std::filesystem::path(storageRoot ? storageRoot : "storage/uploads");
      while (true) {
        auto seconds = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm tm{}; gmtime_r(&seconds,&tm); char buffer[32]; std::strftime(buffer,sizeof(buffer),"%Y-%m-%dT%H:%M:%SZ",&tm);
        auto rows=cleanupDb.query("SELECT id,storage_key FROM files WHERE expires_at < '"+std::string(buffer)+"' AND deleted_at IS NULL;");
        for(const auto& row:rows){if(row.size()<2)continue;std::error_code error;std::filesystem::remove(root/row[1],error);std::filesystem::remove(root/"thumbnails"/(row[0]+".jpg"),error);cleanupDb.execute("UPDATE shares SET revoked_at='"+std::string(buffer)+"' WHERE file_id='"+row[0]+"' AND revoked_at IS NULL;");cleanupDb.execute("UPDATE files SET deleted_at='"+std::string(buffer)+"',status='expired' WHERE id='"+row[0]+"';");}
        std::this_thread::sleep_for(std::chrono::seconds(30));
      }
    });
    cleanupWorker.detach();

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
