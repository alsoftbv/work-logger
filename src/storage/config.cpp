#include "storage/config.hpp"
#include "storage/database.hpp"
#include <cstdlib>
#include <filesystem>

namespace fs = std::filesystem;

std::string ConfigManager::get_config_dir()
{
    const char *home = std::getenv("HOME");
    if (!home)
    {
        throw std::runtime_error("HOME environment variable not set");
    }
    return std::string(home) + "/.wlog";
}

std::string ConfigManager::get_logos_dir()
{
    return get_config_dir() + "/logos";
}

bool ConfigManager::config_exists()
{
    if (!Database::db_exists())
    {
        return false;
    }

    auto db = Database::open();
    SQLite::Statement query(db, "SELECT COUNT(*) FROM company");
    query.executeStep();
    return query.getColumn(0).getInt() > 0;
}

void ConfigManager::ensure_directories()
{
    fs::create_directories(get_config_dir());
    fs::create_directories(get_logos_dir());
}

AppConfig ConfigManager::load()
{
    AppConfig config;
    if (!Database::db_exists())
    {
        return config;
    }

    auto db = Database::open();
    SQLite::Statement query(db,
        "SELECT name, address_line1, address_line2, kvk, btw, "
        "bank_account, tag, logo_path, currency, sender_name, website "
        "FROM company WHERE id = 1");

    if (query.executeStep())
    {
        config.company.name = query.getColumn(0).getString();
        config.company.address_line1 = query.getColumn(1).getString();
        config.company.address_line2 = query.getColumn(2).getString();
        config.company.kvk = query.getColumn(3).getString();
        config.company.btw = query.getColumn(4).getString();
        config.company.bank_account = query.getColumn(5).getString();
        config.company.tag = query.getColumn(6).getString();
        config.company.logo_path = query.getColumn(7).getString();
        config.company.currency = query.getColumn(8).getString();
        config.company.sender_name = query.getColumn(9).getString();
        config.company.website = query.getColumn(10).getString();
    }

    return config;
}

void ConfigManager::save(const AppConfig &config)
{
    auto db = Database::open();
    SQLite::Statement stmt(db,
        "INSERT INTO company (id, name, address_line1, address_line2, kvk, btw, "
        "bank_account, tag, logo_path, currency, sender_name, website) "
        "VALUES (1, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(id) DO UPDATE SET "
        "name = excluded.name, "
        "address_line1 = excluded.address_line1, "
        "address_line2 = excluded.address_line2, "
        "kvk = excluded.kvk, "
        "btw = excluded.btw, "
        "bank_account = excluded.bank_account, "
        "tag = excluded.tag, "
        "logo_path = excluded.logo_path, "
        "currency = excluded.currency, "
        "sender_name = excluded.sender_name, "
        "website = excluded.website");

    stmt.bind(1, config.company.name);
    stmt.bind(2, config.company.address_line1);
    stmt.bind(3, config.company.address_line2);
    stmt.bind(4, config.company.kvk);
    stmt.bind(5, config.company.btw);
    stmt.bind(6, config.company.bank_account);
    stmt.bind(7, config.company.tag);
    stmt.bind(8, config.company.logo_path);
    stmt.bind(9, config.company.currency);
    stmt.bind(10, config.company.sender_name);
    stmt.bind(11, config.company.website);
    stmt.exec();
}
