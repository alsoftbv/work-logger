#pragma once

#include <string>
#include <vector>

struct Expense
{
    int id = 0;
    std::string date;
    std::string description;
    double amount = 0.0;
    std::string receipt_path;
};

class ExpenseManager
{
public:
    static std::string get_receipts_dir();
    static bool is_supported_receipt(const std::string &path);
    static std::string resolve_receipt_path(const Expense &expense);

    static Expense add(const std::string &client_id,
                       const std::string &date,
                       const std::string &description,
                       double amount,
                       const std::string &receipt_source = "");

    static std::vector<Expense> list(const std::string &client_id,
                                     const std::string &month_key);

    static bool remove(const std::string &client_id, int expense_id);

    static double total(const std::vector<Expense> &expenses);
};
