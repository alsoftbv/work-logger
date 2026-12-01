#include "storage/client.hpp"
#include "storage/config.hpp"
#include "storage/database.hpp"
#include <chrono>
#include <iomanip>
#include <sstream>

bool ClientManager::client_exists(const std::string &client_id)
{
    if (!Database::db_exists())
    {
        return false;
    }

    auto db = Database::open();
    SQLite::Statement query(db, "SELECT 1 FROM clients WHERE id = ?");
    query.bind(1, client_id);
    return query.executeStep();
}

ClientData ClientManager::load(const std::string &client_id)
{
    ClientData data;
    if (!Database::db_exists())
    {
        return data;
    }

    auto db = Database::open();
    SQLite::Statement client_query(db,
        "SELECT name, address_line1, address_line2, hourly_rate, "
        "payment_term_days, tag, next_invoice_number, contact_name, email "
        "FROM clients WHERE id = ?");
    client_query.bind(1, client_id);

    if (!client_query.executeStep())
    {
        return data;
    }

    data.name = client_query.getColumn(0).getString();
    data.address_line1 = client_query.getColumn(1).getString();
    data.address_line2 = client_query.getColumn(2).getString();
    data.hourly_rate = client_query.getColumn(3).getDouble();
    data.payment_term_days = client_query.getColumn(4).getInt();
    data.tag = client_query.getColumn(5).getString();
    data.next_invoice_number = client_query.getColumn(6).getInt();
    data.contact_name = client_query.getColumn(7).getString();
    data.email = client_query.getColumn(8).getString();

    SQLite::Statement log_query(db,
        "SELECT date, hours, message FROM work_logs WHERE client_id = ? ORDER BY date");
    log_query.bind(1, client_id);

    while (log_query.executeStep())
    {
        std::string date = log_query.getColumn(0).getString();
        double hours = log_query.getColumn(1).getDouble();
        std::string message = log_query.getColumn(2).getString();
        data.logs[date.substr(0, 7)][date] = WorkLog{hours, message};
    }

    return data;
}

void ClientManager::save(const std::string &client_id, const ClientData &data)
{
    auto db = Database::open();
    SQLite::Transaction transaction(db);

    SQLite::Statement upsert(db,
        "INSERT INTO clients (id, name, address_line1, address_line2, hourly_rate, "
        "payment_term_days, tag, next_invoice_number, contact_name, email) "
        "VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?) "
        "ON CONFLICT(id) DO UPDATE SET "
        "name = excluded.name, "
        "address_line1 = excluded.address_line1, "
        "address_line2 = excluded.address_line2, "
        "hourly_rate = excluded.hourly_rate, "
        "payment_term_days = excluded.payment_term_days, "
        "tag = excluded.tag, "
        "next_invoice_number = excluded.next_invoice_number, "
        "contact_name = excluded.contact_name, "
        "email = excluded.email");

    upsert.bind(1, client_id);
    upsert.bind(2, data.name);
    upsert.bind(3, data.address_line1);
    upsert.bind(4, data.address_line2);
    upsert.bind(5, data.hourly_rate);
    upsert.bind(6, data.payment_term_days);
    upsert.bind(7, data.tag);
    upsert.bind(8, data.next_invoice_number);
    upsert.bind(9, data.contact_name);
    upsert.bind(10, data.email);
    upsert.exec();

    SQLite::Statement del(db, "DELETE FROM work_logs WHERE client_id = ?");
    del.bind(1, client_id);
    del.exec();

    SQLite::Statement insert(db,
        "INSERT INTO work_logs (client_id, date, hours, message) VALUES (?, ?, ?, ?)");

    for (const auto &[month_key, entries] : data.logs)
    {
        for (const auto &[date, log] : entries)
        {
            insert.bind(1, client_id);
            insert.bind(2, date);
            insert.bind(3, log.hours);
            insert.bind(4, log.message);
            insert.exec();
            insert.reset();
        }
    }

    transaction.commit();
}

void ClientManager::add_work_log(const std::string &client_id,
                                  const std::string &date,
                                  double hours,
                                  const std::string &message)
{
    auto db = Database::open();
    SQLite::Transaction transaction(db);

    SQLite::Statement ensure(db, "INSERT OR IGNORE INTO clients (id) VALUES (?)");
    ensure.bind(1, client_id);
    ensure.exec();

    SQLite::Statement insert(db,
        "INSERT INTO work_logs (client_id, date, hours, message) VALUES (?, ?, ?, ?) "
        "ON CONFLICT(client_id, date) DO UPDATE SET "
        "hours = excluded.hours, "
        "message = excluded.message");
    insert.bind(1, client_id);
    insert.bind(2, date);
    insert.bind(3, hours);
    insert.bind(4, message);
    insert.exec();

    transaction.commit();
}

double ClientManager::get_month_total_hours(const ClientData &client,
                                             const std::string &month_key)
{
    double total = 0.0;
    auto it = client.logs.find(month_key);
    if (it != client.logs.end())
    {
        for (const auto &[date, log] : it->second)
        {
            total += log.hours;
        }
    }
    return total;
}

std::string ClientManager::get_previous_month_key()
{
    auto now = std::chrono::system_clock::now();
    auto now_time = std::chrono::system_clock::to_time_t(now);
    std::tm tm = *std::localtime(&now_time);

    if (tm.tm_mon == 0)
    {
        tm.tm_year--;
        tm.tm_mon = 11;
    }
    else
    {
        tm.tm_mon--;
    }

    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m");
    return oss.str();
}

int ClientManager::increment_invoice_number(const std::string &client_id)
{
    auto db = Database::open();
    SQLite::Transaction transaction(db);

    SQLite::Statement ensure(db, "INSERT OR IGNORE INTO clients (id) VALUES (?)");
    ensure.bind(1, client_id);
    ensure.exec();

    SQLite::Statement query(db, "SELECT next_invoice_number FROM clients WHERE id = ?");
    query.bind(1, client_id);
    query.executeStep();
    int invoice_num = query.getColumn(0).getInt();

    SQLite::Statement update(db,
        "UPDATE clients SET next_invoice_number = next_invoice_number + 1 WHERE id = ?");
    update.bind(1, client_id);
    update.exec();

    transaction.commit();
    return invoice_num;
}
