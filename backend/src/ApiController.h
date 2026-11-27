#pragma once
#include <drogon/drogon.h>
#include "Database.h"

class ApiController {
public:
  explicit ApiController(Database& database);
  void registerRoutes();

private:
  Database& database_;
};
