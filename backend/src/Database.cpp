#include "Database.h"
#include <filesystem>
#include <iostream>

Database::Database(std::string path) : path_(std::move(path)) {
  std::filesystem::create_directories(std::filesystem::path(path_).parent_path());
}

Database::~Database() {
  if (db_) sqlite3_close(db_);
}

bool Database::initialize() {
  if (sqlite3_open(path_.c_str(), &db_) != SQLITE_OK) {
    std::cerr << "Failed to open database: " << sqlite3_errmsg(db_) << '\n';
    return false;
  }
  const char* schema = R"SQL(
    PRAGMA foreign_keys = ON;
    CREATE TABLE IF NOT EXISTS users (id TEXT PRIMARY KEY, username TEXT NOT NULL UNIQUE, email TEXT UNIQUE, phone TEXT UNIQUE, password_hash TEXT, created_at TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS files (id TEXT PRIMARY KEY, owner_id TEXT, original_name TEXT NOT NULL, mime_type TEXT NOT NULL, size_bytes INTEGER NOT NULL, storage_key TEXT NOT NULL UNIQUE, status TEXT NOT NULL DEFAULT 'uploaded', created_at TEXT NOT NULL, expires_at TEXT NOT NULL, deleted_at TEXT);
    CREATE TABLE IF NOT EXISTS shares (id TEXT PRIMARY KEY, file_id TEXT NOT NULL, sender_id TEXT, recipient_id TEXT, token_hash TEXT NOT NULL UNIQUE, permission_type TEXT NOT NULL DEFAULT 'download', max_downloads INTEGER, download_count INTEGER NOT NULL DEFAULT 0, created_at TEXT NOT NULL, expires_at TEXT NOT NULL, revoked_at TEXT);
    CREATE TABLE IF NOT EXISTS notifications (id TEXT PRIMARY KEY, user_id TEXT NOT NULL, type TEXT NOT NULL, message TEXT NOT NULL, is_read INTEGER NOT NULL DEFAULT 0, created_at TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS contacts (id TEXT PRIMARY KEY, user_id TEXT NOT NULL, contact_name TEXT NOT NULL, contact_identifier TEXT NOT NULL, created_at TEXT NOT NULL, UNIQUE(user_id, contact_identifier));
    CREATE TABLE IF NOT EXISTS media_metadata (id TEXT PRIMARY KEY, file_id TEXT NOT NULL, metadata BLOB, created_at TEXT NOT NULL);
    CREATE TABLE IF NOT EXISTS thumbnails (id TEXT PRIMARY KEY, file_id TEXT NOT NULL, thumbnail BLOB, created_at TEXT NOT NULL);
  )SQL";
  char* error = nullptr;
  if (sqlite3_exec(db_, schema, nullptr, nullptr, &error) != SQLITE_OK) {
    if (error) std::cerr << "Database schema error: " << error << '\n';
    sqlite3_free(error);
    return false;
  }

  bool hasPhone = false;
  auto columns = query("PRAGMA table_info(users);");
  for (const auto& column : columns) {
    if (column.size() >= 2 && column[1] == "phone") hasPhone = true;
  }
  if (!hasPhone) execute("ALTER TABLE users ADD COLUMN phone TEXT;");
  execute("CREATE UNIQUE INDEX IF NOT EXISTS idx_users_phone ON users(phone);");

  return true;
}

bool Database::execute(const std::string& sql) {
  char* error = nullptr;
  if (sqlite3_exec(db_, sql.c_str(), nullptr, nullptr, &error) != SQLITE_OK) {
    if (error) std::cerr << "SQL error: " << error << '\n';
    sqlite3_free(error);
    return false;
  }
  return true;
}

std::vector<std::vector<std::string>> Database::query(const std::string& sql) const {
  std::vector<std::vector<std::string>> rows;
  sqlite3_stmt* statement = nullptr;
  if (sqlite3_prepare_v2(db_, sql.c_str(), -1, &statement, nullptr) != SQLITE_OK) return rows;
  while (sqlite3_step(statement) == SQLITE_ROW) {
    std::vector<std::string> row;
    const int columns = sqlite3_column_count(statement);
    for (int i = 0; i < columns; ++i) {
      const unsigned char* value = sqlite3_column_text(statement, i);
      row.emplace_back(value ? reinterpret_cast<const char*>(value) : "");
    }
    rows.push_back(std::move(row));
  }
  sqlite3_finalize(statement);
  return rows;
}
