#include "storage/expense.hpp"
#include "storage/config.hpp"
#include "storage/database.hpp"
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;

static std::string lowercase_extension(const std::string &path)
{
    std::string ext = fs::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

std::string ExpenseManager::get_receipts_dir()
{
    return ConfigManager::get_config_dir() + "/receipts";
}

bool ExpenseManager::is_supported_receipt(const std::string &path)
{
    std::string ext = lowercase_extension(path);
    return ext == ".pdf" || ext == ".jpg" || ext == ".jpeg" || ext == ".png";
}

std::string ExpenseManager::resolve_receipt_path(const Expense &expense)
{
    if (expense.receipt_path.empty())
        return "";

    fs::path path(expense.receipt_path);
    if (path.is_absolute())
        return path.string();
    return (fs::path(ConfigManager::get_config_dir()) / path).string();
}

Expense ExpenseManager::add(const std::string &client_id,
                            const std::string &date,
                            const std::string &description,
                            double amount,
                            const std::string &receipt_source)
{
    if (!receipt_source.empty())
    {
        if (!fs::is_regular_file(receipt_source))
            throw std::runtime_error("Receipt file not found: " + receipt_source);
        if (!is_supported_receipt(receipt_source))
            throw std::runtime_error("Unsupported receipt format (use PDF, JPEG or PNG): " + receipt_source);
    }

    auto db = Database::open();
    SQLite::Transaction transaction(db);

    SQLite::Statement ensure(db, "INSERT OR IGNORE INTO clients (id) VALUES (?)");
    ensure.bind(1, client_id);
    ensure.exec();

    SQLite::Statement insert(db,
        "INSERT INTO expenses (client_id, date, description, amount) VALUES (?, ?, ?, ?)");
    insert.bind(1, client_id);
    insert.bind(2, date);
    insert.bind(3, description);
    insert.bind(4, amount);
    insert.exec();

    Expense expense;
    expense.id = static_cast<int>(db.getLastInsertRowid());
    expense.date = date;
    expense.description = description;
    expense.amount = amount;

    fs::path copied;
    if (!receipt_source.empty())
    {
        fs::path relative = fs::path("receipts") / client_id /
                            (std::to_string(expense.id) + "-" + fs::path(receipt_source).filename().string());
        copied = fs::path(ConfigManager::get_config_dir()) / relative;
        fs::create_directories(copied.parent_path());
        fs::copy_file(receipt_source, copied, fs::copy_options::overwrite_existing);

        expense.receipt_path = relative.string();
        SQLite::Statement update(db, "UPDATE expenses SET receipt_path = ? WHERE id = ?");
        update.bind(1, expense.receipt_path);
        update.bind(2, expense.id);
        update.exec();
    }

    try
    {
        transaction.commit();
    }
    catch (...)
    {
        if (!copied.empty())
        {
            std::error_code ec;
            fs::remove(copied, ec);
        }
        throw;
    }

    return expense;
}

std::vector<Expense> ExpenseManager::list(const std::string &client_id,
                                          const std::string &month_key)
{
    std::vector<Expense> expenses;
    if (!Database::db_exists())
        return expenses;

    auto db = Database::open();
    SQLite::Statement query(db,
        "SELECT id, date, description, amount, receipt_path FROM expenses "
        "WHERE client_id = ? AND substr(date, 1, 7) = ? ORDER BY date, id");
    query.bind(1, client_id);
    query.bind(2, month_key);

    while (query.executeStep())
    {
        Expense expense;
        expense.id = query.getColumn(0).getInt();
        expense.date = query.getColumn(1).getString();
        expense.description = query.getColumn(2).getString();
        expense.amount = query.getColumn(3).getDouble();
        expense.receipt_path = query.getColumn(4).getString();
        expenses.push_back(expense);
    }

    return expenses;
}

bool ExpenseManager::remove(const std::string &client_id, int expense_id)
{
    if (!Database::db_exists())
        return false;

    auto db = Database::open();

    SQLite::Statement query(db, "SELECT receipt_path FROM expenses WHERE id = ? AND client_id = ?");
    query.bind(1, expense_id);
    query.bind(2, client_id);
    if (!query.executeStep())
        return false;

    Expense expense;
    expense.receipt_path = query.getColumn(0).getString();

    SQLite::Statement del(db, "DELETE FROM expenses WHERE id = ? AND client_id = ?");
    del.bind(1, expense_id);
    del.bind(2, client_id);
    del.exec();

    std::string receipt = resolve_receipt_path(expense);
    if (!receipt.empty() && fs::path(expense.receipt_path).is_relative())
    {
        std::error_code ec;
        fs::remove(receipt, ec);
    }

    return true;
}

double ExpenseManager::total(const std::vector<Expense> &expenses)
{
    double sum = 0.0;
    for (const auto &expense : expenses)
        sum += expense.amount;
    return sum;
}
