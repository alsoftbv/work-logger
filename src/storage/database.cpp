#include "storage/database.hpp"
#include "storage/config.hpp"
#include <filesystem>

namespace fs = std::filesystem;

std::string Database::get_db_path()
{
    return ConfigManager::get_config_dir() + "/wlog.db";
}

bool Database::db_exists()
{
    return fs::exists(get_db_path());
}

static void ensure_column(SQLite::Database &db, const std::string &table, const std::string &column)
{
    SQLite::Statement query(db, "SELECT 1 FROM pragma_table_info(?) WHERE name = ?");
    query.bind(1, table);
    query.bind(2, column);
    if (!query.executeStep())
        db.exec("ALTER TABLE " + table + " ADD COLUMN " + column + " TEXT NOT NULL DEFAULT ''");
}

SQLite::Database Database::open()
{
    ConfigManager::ensure_directories();

    SQLite::Database db(get_db_path(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
    db.exec("PRAGMA foreign_keys = ON");

    db.exec(R"(
        CREATE TABLE IF NOT EXISTS company (
            id INTEGER PRIMARY KEY CHECK (id = 1),
            name TEXT NOT NULL DEFAULT '',
            address_line1 TEXT NOT NULL DEFAULT '',
            address_line2 TEXT NOT NULL DEFAULT '',
            kvk TEXT NOT NULL DEFAULT '',
            btw TEXT NOT NULL DEFAULT '',
            bank_account TEXT NOT NULL DEFAULT '',
            tag TEXT NOT NULL DEFAULT '',
            logo_path TEXT NOT NULL DEFAULT '',
            currency TEXT NOT NULL DEFAULT 'EUR',
            sender_name TEXT NOT NULL DEFAULT '',
            website TEXT NOT NULL DEFAULT ''
        )
    )");

    db.exec(R"(
        CREATE TABLE IF NOT EXISTS clients (
            id TEXT PRIMARY KEY,
            name TEXT NOT NULL DEFAULT '',
            address_line1 TEXT NOT NULL DEFAULT '',
            address_line2 TEXT NOT NULL DEFAULT '',
            hourly_rate REAL NOT NULL DEFAULT 0,
            payment_term_days INTEGER NOT NULL DEFAULT 14,
            tag TEXT NOT NULL DEFAULT '',
            next_invoice_number INTEGER NOT NULL DEFAULT 1,
            contact_name TEXT NOT NULL DEFAULT '',
            email TEXT NOT NULL DEFAULT ''
        )
    )");

    db.exec(R"(
        CREATE TABLE IF NOT EXISTS work_logs (
            client_id TEXT NOT NULL REFERENCES clients(id) ON DELETE CASCADE,
            date TEXT NOT NULL,
            hours REAL NOT NULL DEFAULT 0,
            message TEXT NOT NULL DEFAULT '',
            PRIMARY KEY (client_id, date)
        )
    )");

    db.exec(R"(
        CREATE TABLE IF NOT EXISTS expenses (
            id INTEGER PRIMARY KEY AUTOINCREMENT,
            client_id TEXT NOT NULL REFERENCES clients(id) ON DELETE CASCADE,
            date TEXT NOT NULL,
            description TEXT NOT NULL DEFAULT '',
            amount REAL NOT NULL DEFAULT 0,
            receipt_path TEXT NOT NULL DEFAULT ''
        )
    )");

    ensure_column(db, "company", "sender_name");
    ensure_column(db, "company", "website");
    ensure_column(db, "clients", "contact_name");
    ensure_column(db, "clients", "email");

    return db;
}
