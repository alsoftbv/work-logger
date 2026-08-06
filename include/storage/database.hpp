#pragma once

#include <string>
#include <SQLiteCpp/SQLiteCpp.h>

class Database
{
public:
    static std::string get_db_path();
    static bool db_exists();
    static SQLite::Database open();
};
