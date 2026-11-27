#include "ApiController.h"
#include <openssl/sha.h>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <random>
#include <sstream>
#include <json/json.h>

namespace {
std::string escapeSql(const std::string& value) {
  std::string out;
  out.reserve(value.size());
  for (char c : value) {
    if (c == '\'') out += "''";
    else out += c;
  }
  return out;
}

std::string uuid() {
  std::random_device rd;
  std::mt19937_64 rng(rd());
  std::uniform_int_distribution<unsigned int> dist(0, 15);
  const char* hex = "0123456789abcdef";
  std::string id;
  for (int i = 0; i < 32; ++i) {
    id += hex[dist(rng)];
  }
  return id;
}

std::string sha256(const std::string& value) {
  unsigned char digest[SHA256_DIGEST_LENGTH];
  SHA256(reinterpret_cast<const unsigned char*>(value.data()), value.size(), digest);
  std::ostringstream out;
  out << std::hex;
  for (unsigned char byte : digest) out << std::setw(2) << std::setfill('0') << static_cast<int>(byte);
  return out.str();
}

std::string nowUtc(int secondsAhead = 0) {
  auto time = std::chrono::system_clock::now() + std::chrono::seconds(secondsAhead);
  auto seconds = std::chrono::system_clock::to_time_t(time);
  std::tm tm{};
  gmtime_r(&seconds, &tm);
  char buffer[32];
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%dT%H:%M:%SZ", &tm);
  return buffer;
}

Json::Value userJson(const std::string& id, const std::string& username) {
  Json::Value result;
  result["id"] = id;
  result["username"] = username;
  return result;
}

std::string pathSegment(const drogon::HttpRequestPtr& request, std::size_t index) {
  std::vector<std::string> segments;
  std::stringstream stream(request->getPath());
  std::string segment;
  while (std::getline(stream, segment, '/')) {
    if (!segment.empty()) segments.push_back(segment);
  }
  return index < segments.size() ? segments[index] : "";
}
}

ApiController::ApiController(Database& database) : database_(database) {}

void ApiController::registerRoutes() {
  drogon::app().registerHandler("/api/v1/health",
    [](const drogon::HttpRequestPtr&, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      Json::Value body;
      body["status"] = "ok";
      body["service"] = "DropX";
      callback(drogon::HttpResponse::newHttpJsonResponse(body));
    }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/auth/register",
    [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      auto json = request->getJsonObject();
      if (!json || !json->isMember("username") || (*json)["username"].asString().empty()) {
        callback(drogon::HttpResponse::newHttpJsonResponse(Json::Value(Json::objectValue)));
        return;
      }
      auto username = (*json)["username"].asString();
      auto id = uuid();
      auto token = sha256(id + uuid());
      auto sql = "INSERT INTO users(id, username, password_hash, created_at) VALUES('" + escapeSql(id) + "','" + escapeSql(username) + "','" + escapeSql(token) + "','" + nowUtc() + "');";
      if (!database_.execute(sql)) {
        Json::Value body;
        body["error"] = "Username already exists";
        auto response = drogon::HttpResponse::newHttpJsonResponse(body);
        response->setStatusCode(drogon::k400BadRequest);
        callback(response);
        return;
      }
      Json::Value body = userJson(id, username);
      body["token"] = token;
      callback(drogon::HttpResponse::newHttpJsonResponse(body));
    }, {drogon::Post});

  drogon::app().registerHandler("/api/v1/auth/login",
    [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      auto json = request->getJsonObject();
      if (!json || !json->isMember("username")) {
        Json::Value body;
        body["error"] = "Username is required";
        callback(drogon::HttpResponse::newHttpJsonResponse(body));
        return;
      }
      auto username = (*json)["username"].asString();
      auto rows = database_.query("SELECT id, password_hash FROM users WHERE username='" + escapeSql(username) + "' LIMIT 1;");
      if (rows.empty()) {
        Json::Value body;
        body["error"] = "User not found";
        auto response = drogon::HttpResponse::newHttpJsonResponse(body);
        response->setStatusCode(drogon::k404NotFound);
        callback(response);
        return;
      }
      Json::Value body = userJson(rows[0][0], username);
      body["token"] = rows[0][1];
      callback(drogon::HttpResponse::newHttpJsonResponse(body));
    }, {drogon::Post});

  drogon::app().registerHandler("/api/v1/files",
    [this](const drogon::HttpRequestPtr&, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      auto rows = database_.query("SELECT id, original_name, mime_type, size_bytes, status, created_at, expires_at FROM files WHERE deleted_at IS NULL ORDER BY created_at DESC LIMIT 100;");
      Json::Value files(Json::arrayValue);
      for (const auto& row : rows) {
        Json::Value file;
        file["id"] = row[0];
        file["original_name"] = row[1];
        file["mime_type"] = row[2];
        file["size_bytes"] = std::stoll(row[3]);
        file["status"] = row[4];
        file["created_at"] = row[5];
        file["expires_at"] = row[6];
        files.append(file);
      }
      callback(drogon::HttpResponse::newHttpJsonResponse(files));
    }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/files/upload",
    [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      drogon::MultiPartParser parser;
      if (parser.parse(request) != 0 || parser.getFiles().empty()) {
        Json::Value body;
        body["error"] = "A file is required";
        callback(drogon::HttpResponse::newHttpJsonResponse(body));
        return;
      }
      const auto& file = parser.getFiles()[0];
      const auto id = uuid();
      const auto storageKey = id + ".bin";
      auto root = std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads");
      std::filesystem::create_directories(root);
      auto target = std::filesystem::absolute(root / storageKey);
      if (file.saveAs(target.string()) != 0) {
        Json::Value body;
        body["error"] = "Upload could not be stored";
        callback(drogon::HttpResponse::newHttpJsonResponse(body));
        return;
      }
      auto size = std::filesystem::file_size(target);
      auto mime = std::string("application/octet-stream");
      auto expires = nowUtc(86400);
      auto sql = "INSERT INTO files(id, original_name, mime_type, size_bytes, storage_key, created_at, expires_at) VALUES('" + id + "','" + escapeSql(file.getFileName()) + "','" + escapeSql(mime) + "'," + std::to_string(size) + ",'" + storageKey + "','" + nowUtc() + "','" + expires + "');";
      if (!database_.execute(sql)) {
        std::filesystem::remove(target);
        Json::Value body;
        body["error"] = "Upload could not be recorded";
        callback(drogon::HttpResponse::newHttpJsonResponse(body));
        return;
      }
      Json::Value body;
      body["id"] = id;
      body["original_name"] = file.getFileName();
      body["mime_type"] = mime;
      body["size_bytes"] = static_cast<Json::UInt64>(size);
      body["expires_at"] = expires;
      body["status"] = "uploaded";
      callback(drogon::HttpResponse::newHttpJsonResponse(body));
    }, {drogon::Post});

  drogon::app().registerHandler("/api/v1/files/{id}",
    [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      auto id = pathSegment(request, 3);
      auto rows = database_.query("SELECT original_name, mime_type, size_bytes, storage_key, expires_at FROM files WHERE id='" + escapeSql(id) + "' AND deleted_at IS NULL;");
      if (rows.empty()) {
        Json::Value body;
        body["error"] = "File not found";
        callback(drogon::HttpResponse::newHttpJsonResponse(body));
        return;
      }
      Json::Value body;
      body["id"] = id;
      body["original_name"] = rows[0][0];
      body["mime_type"] = rows[0][1];
      body["size_bytes"] = std::stoll(rows[0][2]);
      body["expires_at"] = rows[0][4];
      callback(drogon::HttpResponse::newHttpJsonResponse(body));
    }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/files/{id}/download",
    [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      auto id = pathSegment(request, 3);
      auto rows = database_.query("SELECT original_name, mime_type, storage_key FROM files WHERE id='" + escapeSql(id) + "' AND deleted_at IS NULL;");
      if (rows.empty()) {
        callback(drogon::HttpResponse::newNotFoundResponse());
        return;
      }
      auto root = std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads");
      auto path = root / rows[0][2];
      if (!std::filesystem::exists(path)) {
        callback(drogon::HttpResponse::newNotFoundResponse());
        return;
      }
      callback(drogon::HttpResponse::newFileResponse(path.string(), rows[0][0], drogon::CT_CUSTOM, rows[0][1], request));
    }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/files/{id}/shares",
    [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      auto fileId = pathSegment(request, 3);
      auto files = database_.query("SELECT id FROM files WHERE id='" + escapeSql(fileId) + "' AND deleted_at IS NULL;");
      if (files.empty()) {
        callback(drogon::HttpResponse::newNotFoundResponse());
        return;
      }
      auto json = request->getJsonObject();
      auto expires = nowUtc(86400);
      auto token = uuid() + uuid();
      auto tokenHash = sha256(token);
      auto shareId = uuid();
      auto sql = "INSERT INTO shares(id,file_id,token_hash,permission_type,created_at,expires_at) VALUES('" + shareId + "','" + escapeSql(fileId) + "','" + tokenHash + "','download','" + nowUtc() + "','" + expires + "');";
      database_.execute(sql);
      Json::Value body;
      body["id"] = shareId;
      body["token"] = token;
      body["expires_at"] = expires;
      if (json) body["permission_type"] = json->isMember("permission") ? (*json)["permission"].asString() : "download";
      callback(drogon::HttpResponse::newHttpJsonResponse(body));
    }, {drogon::Post});

  drogon::app().registerHandler("/api/v1/public/shares/{token}",
    [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      auto token = pathSegment(request, 4);
      auto tokenHash = sha256(token);
      auto rows = database_.query("SELECT s.file_id, s.expires_at, s.revoked_at, f.original_name, f.mime_type, f.size_bytes FROM shares s JOIN files f ON f.id=s.file_id WHERE s.token_hash='" + tokenHash + "' AND f.deleted_at IS NULL;");
      if (rows.empty()) {
        callback(drogon::HttpResponse::newNotFoundResponse());
        return;
      }
      if (!rows[0][2].empty() || rows[0][1] < nowUtc()) {
        Json::Value body;
        body["error"] = "This share has expired";
        callback(drogon::HttpResponse::newHttpJsonResponse(body));
        return;
      }
      Json::Value body;
      body["file_id"] = rows[0][0];
      body["original_name"] = rows[0][3];
      body["mime_type"] = rows[0][4];
      body["size_bytes"] = std::stoll(rows[0][5]);
      body["expires_at"] = rows[0][1];
      callback(drogon::HttpResponse::newHttpJsonResponse(body));
    }, {drogon::Get});

  drogon::app().registerHandler("/api/v1/public/shares/{token}/download",
    [this](const drogon::HttpRequestPtr& request, std::function<void(const drogon::HttpResponsePtr&)>&& callback) {
      auto token = pathSegment(request, 4);
      auto rows = database_.query("SELECT s.file_id,s.expires_at,s.revoked_at,s.download_count,s.max_downloads,f.original_name,f.mime_type,f.storage_key FROM shares s JOIN files f ON f.id=s.file_id WHERE s.token_hash='" + sha256(token) + "' AND f.deleted_at IS NULL;");
      if (rows.empty() || !rows[0][2].empty() || rows[0][1] < nowUtc()) {
        callback(drogon::HttpResponse::newNotFoundResponse());
        return;
      }
      if (!rows[0][4].empty() && std::stoi(rows[0][3]) >= std::stoi(rows[0][4])) {
        Json::Value body;
        body["error"] = "Download limit reached";
        callback(drogon::HttpResponse::newHttpJsonResponse(body));
        return;
      }
      if (!rows[0][4].empty()) database_.execute("UPDATE shares SET download_count=download_count+1 WHERE token_hash='" + sha256(token) + "';");
      auto root = std::filesystem::path(std::getenv("DROPX_STORAGE_ROOT") ? std::getenv("DROPX_STORAGE_ROOT") : "storage/uploads");
      auto path = root / rows[0][7];
      if (!std::filesystem::exists(path)) {
        callback(drogon::HttpResponse::newNotFoundResponse());
        return;
      }
      callback(drogon::HttpResponse::newFileResponse(path.string(), rows[0][5], drogon::CT_CUSTOM, rows[0][6], request));
    }, {drogon::Get});
}
