#pragma once
#include <sqlite3.h>
#include <string>
#include <vector>

class Database {
public:
  explicit Database(std::string path);
  ~Database();
  Database(const Database&) = delete;
  Database& operator=(const Database&) = delete;

  bool initialize();
  bool execute(const std::string& sql);
  std::vector<std::vector<std::string>> query(const std::string& sql) const;
  sqlite3* handle() const { return db_; }

private:
  sqlite3* db_ = nullptr;
  std::string path_;
};
