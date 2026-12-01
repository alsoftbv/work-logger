#include <gtest/gtest.h>
#include <filesystem>
#include <SQLiteCpp/SQLiteCpp.h>
#include "mail/composer.hpp"
#include "storage/client.hpp"
#include "storage/config.hpp"
#include "storage/database.hpp"

namespace fs = std::filesystem;

TEST(MailTest, MonthName)
{
    EXPECT_EQ(Mail::month_name("2026-10"), "October");
    EXPECT_EQ(Mail::month_name("2027-01"), "January");
    EXPECT_EQ(Mail::month_name("garbage"), "garbage");
}

TEST(MailTest, Subject)
{
    EXPECT_EQ(Mail::build_subject("2026-10"), "Invoice and work report - October 2026");
}

TEST(MailTest, Body)
{
    EXPECT_EQ(Mail::build_body("Wim", "2026-10", "Jane Doe", "https://example.com"),
              "Hello Wim,\n\n"
              "I'm sending the payment invoice and the work report for October attached.\n\n"
              "Kind regards,\n"
              "Jane Doe\n"
              "https://example.com");
}

TEST(MailTest, BodyWithoutWebsite)
{
    EXPECT_EQ(Mail::build_body("Wim", "2026-11", "Jane Doe", ""),
              "Hello Wim,\n\n"
              "I'm sending the payment invoice and the work report for November attached.\n\n"
              "Kind regards,\n"
              "Jane Doe");
}

TEST(MailTest, MissingAttachmentThrows)
{
    MailDraft draft{"someone@example.com", "Subject", "Body", {"/nonexistent/wlog-missing.pdf"}};
    EXPECT_THROW(Mail::open_draft(draft), std::runtime_error);
}

class MailStorageTest : public ::testing::Test
{
protected:
    std::string test_dir;

    void SetUp() override
    {
        test_dir = fs::temp_directory_path() / "wlog_test_mail";
        fs::remove_all(test_dir);
        fs::create_directories(test_dir);
        setenv("HOME", test_dir.c_str(), 1);
        ConfigManager::ensure_directories();
    }

    void TearDown() override
    {
        fs::remove_all(test_dir);
    }
};

TEST_F(MailStorageTest, ClientContactRoundTrip)
{
    ClientData client;
    client.name = "Mail Client";
    client.tag = "MC";
    client.contact_name = "Wim";
    client.email = "wim@example.com";
    ClientManager::save("mailclient", client);

    ClientData loaded = ClientManager::load("mailclient");
    EXPECT_EQ(loaded.contact_name, "Wim");
    EXPECT_EQ(loaded.email, "wim@example.com");
}

TEST_F(MailStorageTest, CompanySenderRoundTrip)
{
    AppConfig config;
    config.company.name = "Sender Co";
    config.company.sender_name = "Jane Doe";
    config.company.website = "https://example.com";
    ConfigManager::save(config);

    AppConfig loaded = ConfigManager::load();
    EXPECT_EQ(loaded.company.sender_name, "Jane Doe");
    EXPECT_EQ(loaded.company.website, "https://example.com");
}

TEST_F(MailStorageTest, ExistingDatabaseGainsMailColumns)
{
    {
        SQLite::Database db(Database::get_db_path(), SQLite::OPEN_READWRITE | SQLite::OPEN_CREATE);
        db.exec("CREATE TABLE company (id INTEGER PRIMARY KEY CHECK (id = 1), "
                "name TEXT NOT NULL DEFAULT '', address_line1 TEXT NOT NULL DEFAULT '', "
                "address_line2 TEXT NOT NULL DEFAULT '', kvk TEXT NOT NULL DEFAULT '', "
                "btw TEXT NOT NULL DEFAULT '', bank_account TEXT NOT NULL DEFAULT '', "
                "tag TEXT NOT NULL DEFAULT '', logo_path TEXT NOT NULL DEFAULT '', "
                "currency TEXT NOT NULL DEFAULT 'EUR')");
        db.exec("CREATE TABLE clients (id TEXT PRIMARY KEY, name TEXT NOT NULL DEFAULT '', "
                "address_line1 TEXT NOT NULL DEFAULT '', address_line2 TEXT NOT NULL DEFAULT '', "
                "hourly_rate REAL NOT NULL DEFAULT 0, payment_term_days INTEGER NOT NULL DEFAULT 14, "
                "tag TEXT NOT NULL DEFAULT '', next_invoice_number INTEGER NOT NULL DEFAULT 1)");
        db.exec("INSERT INTO company (id, name) VALUES (1, 'Old Co')");
        db.exec("INSERT INTO clients (id, name, hourly_rate) VALUES ('old', 'Old Client', 90)");
    }

    ClientData client = ClientManager::load("old");
    EXPECT_EQ(client.name, "Old Client");
    EXPECT_EQ(client.hourly_rate, 90.0);
    EXPECT_TRUE(client.email.empty());
    EXPECT_TRUE(client.contact_name.empty());
    EXPECT_EQ(ConfigManager::load().company.name, "Old Co");

    client.contact_name = "Wim";
    client.email = "wim@example.com";
    ClientManager::save("old", client);
    EXPECT_EQ(ClientManager::load("old").email, "wim@example.com");
    EXPECT_EQ(ClientManager::load("old").name, "Old Client");
}
