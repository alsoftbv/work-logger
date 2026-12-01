#include "command/log.hpp"
#include "storage/config.hpp"
#include "storage/client.hpp"
#include "storage/expense.hpp"
#include "flow/setup.hpp"
#include "flow/client.hpp"
#include "flow/flow_utils.hpp"
#include "mail/composer.hpp"
#include "invoice/generator.hpp"
#include "report/work_log.hpp"
#include "report/receipts.hpp"
#include "billing/constants.hpp"
#include <iostream>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <regex>
#include <vector>
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <optional>
#include <unistd.h>

static std::string get_today()
{
    auto now = std::chrono::system_clock::now();
    auto now_time = std::chrono::system_clock::to_time_t(now);
    std::tm tm = *std::localtime(&now_time);
    std::ostringstream oss;
    oss << std::put_time(&tm, "%Y-%m-%d");
    return oss.str();
}

static std::string format_currency(double amount, const std::string &currency)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2);

    if (currency == "EUR")
        oss << "€ " << amount;
    else if (currency == "USD")
        oss << "$ " << amount;
    else if (currency == "GBP")
        oss << "£ " << amount;
    else
        oss << currency << " " << amount;

    return oss.str();
}

static bool is_valid_date(const std::string &date)
{
    std::regex date_regex("^\\d{4}-\\d{2}-\\d{2}$");
    return std::regex_match(date, date_regex);
}

static std::string format_hours(double hours)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1) << hours;
    return oss.str();
}

static std::optional<std::string> edit_message_in_editor(const std::string &initial)
{
    namespace fs = std::filesystem;
    fs::path path = fs::temp_directory_path() / ("wlog_" + std::to_string(getpid()) + ".txt");

    {
        std::ofstream out(path);
        out << initial << "\n";
    }

    const char *editor = std::getenv("VISUAL");
    if (!editor || !*editor)
        editor = std::getenv("EDITOR");
    if (!editor || !*editor)
        editor = "vim";

    std::error_code before_ec, after_ec;
    auto before = fs::last_write_time(path, before_ec);

    int rc = std::system((std::string(editor) + " \"" + path.string() + "\"").c_str());

    auto after = fs::last_write_time(path, after_ec);
    bool saved = !before_ec && !after_ec && after != before;

    std::string message;
    if (rc == 0 && saved)
    {
        std::ifstream in(path);
        std::string line;
        while (std::getline(in, line))
        {
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t'))
                line.pop_back();
            if (line.empty())
                continue;
            if (!message.empty())
                message += " ";
            message += line;
        }
    }
    fs::remove(path);

    if (rc != 0 || !saved)
        return std::nullopt;
    return message;
}

void run_setup()
{
    SetupFlow::start();
}

void run_client_setup(const std::string &client)
{
    ClientFlow::start(client);
}

void run_log(const WlogOptions &opts)
{
    std::string date = opts.day.empty() ? get_today() : opts.day;

    if (!is_valid_date(date))
    {
        std::cerr << "Invalid date format. Use YYYY-MM-DD." << std::endl;
        return;
    }

    ClientData client = ClientManager::load(opts.client);

    const WorkLog *existing = nullptr;
    auto month_it = client.logs.find(date.substr(0, 7));
    if (month_it != client.logs.end())
    {
        auto date_it = month_it->second.find(date);
        if (date_it != month_it->second.end())
            existing = &date_it->second;
    }

    std::string message = opts.message;

    if (!opts.message_set && isatty(STDIN_FILENO))
    {
        auto edited = edit_message_in_editor(existing ? existing->message : "");
        if (!edited)
        {
            std::cout << "Not saved, nothing logged." << std::endl;
            return;
        }
        message = *edited;
    }

    ClientManager::add_work_log(opts.client, date, opts.hours, message);

    std::cout << std::endl << (existing ? "Updated" : "Logged") << " "
              << format_hours(opts.hours) << " hours for " << client.name
              << " on " << date;
    if (!message.empty())
        std::cout << ": " << message;
    std::cout << std::endl;
}

void run_expense(const WlogOptions &opts)
{
    std::string date = opts.day.empty() ? get_today() : opts.day;

    if (!is_valid_date(date))
    {
        std::cerr << "Invalid date format. Use YYYY-MM-DD." << std::endl;
        return;
    }

    if (opts.hours <= 0)
    {
        std::cerr << "Expense amount must be greater than zero." << std::endl;
        return;
    }

    if (!opts.attach.empty())
    {
        if (!std::filesystem::is_regular_file(opts.attach))
        {
            std::cerr << "Receipt file not found: " << opts.attach << std::endl;
            return;
        }
        if (!ExpenseManager::is_supported_receipt(opts.attach))
        {
            std::cerr << "Unsupported receipt format. Use PDF, JPEG or PNG." << std::endl;
            return;
        }
        Receipts::check(opts.attach);
    }

    std::string description = opts.message;

    if (!opts.message_set && isatty(STDIN_FILENO))
    {
        auto edited = edit_message_in_editor("");
        if (!edited)
        {
            std::cout << "Not saved, no expense added." << std::endl;
            return;
        }
        description = *edited;
    }

    Expense expense = ExpenseManager::add(opts.client, date, description, opts.hours, opts.attach);

    ClientData client = ClientManager::load(opts.client);
    std::string currency = ConfigManager::load().company.currency;

    std::cout << std::endl << "Added expense #" << expense.id << " for " << client.name
              << " on " << date << ": " << format_currency(expense.amount, currency);
    if (!description.empty())
        std::cout << " " << description;
    if (!expense.receipt_path.empty())
        std::cout << " (receipt attached)";
    std::cout << std::endl;
}

void run_remove_expense(const WlogOptions &opts)
{
    if (ExpenseManager::remove(opts.client, opts.remove_expense))
        std::cout << "Removed expense #" << opts.remove_expense << "." << std::endl;
    else
        std::cerr << "Expense #" << opts.remove_expense << " not found for " << opts.client << "." << std::endl;
}

void run_show(const WlogOptions &opts)
{
    ClientData client = ClientManager::load(opts.client);
    std::string today_date = get_today();

    std::string month_key;
    std::string month_display;

    if (opts.today_only)
    {
        month_key = today_date.substr(0, 7);
        month_display = "Today";
    }
    else if (opts.month.empty())
    {
        auto now = std::chrono::system_clock::now();
        auto now_time = std::chrono::system_clock::to_time_t(now);
        std::tm tm = *std::localtime(&now_time);
        std::ostringstream month_oss;
        month_oss << std::put_time(&tm, "%Y-%m");
        month_key = month_oss.str();
        std::ostringstream name_oss;
        name_oss << std::put_time(&tm, "%B %Y");
        month_display = name_oss.str();
    }
    else
    {
        month_key = opts.month;
        std::tm tm = {};
        std::istringstream ss(opts.month + "-01");
        ss >> std::get_time(&tm, "%Y-%m-%d");
        std::ostringstream name_oss;
        name_oss << std::put_time(&tm, "%B %Y");
        month_display = name_oss.str();
    }

    std::vector<std::pair<std::string, WorkLog>> sorted_logs;
    auto month_it = client.logs.find(month_key);
    if (month_it != client.logs.end())
    {
        for (const auto &[date, log] : month_it->second)
        {
            if (opts.today_only && date != today_date)
                continue;
            sorted_logs.push_back({date, log});
        }
    }

    std::vector<Expense> expenses;
    for (const auto &expense : ExpenseManager::list(opts.client, month_key))
    {
        if (opts.today_only && expense.date != today_date)
            continue;
        expenses.push_back(expense);
    }

    std::cout << client.name << " - " << month_display << std::endl;
    std::cout << std::string(40, '-') << std::endl;

    if (sorted_logs.empty() && expenses.empty())
    {
        std::cout << "No logs for this " << (opts.today_only ? "day" : "month") << "." << std::endl;
        return;
    }

    std::sort(sorted_logs.begin(), sorted_logs.end(),
              [](const auto &a, const auto &b) { return a.first < b.first; });

    auto short_date = [](const std::string &date) {
        std::tm dtm = {};
        std::istringstream dss(date);
        dss >> std::get_time(&dtm, "%Y-%m-%d");
        std::ostringstream doss;
        doss << std::put_time(&dtm, "%b %d");
        return doss.str();
    };

    std::string currency = ConfigManager::load().company.currency;

    double total = 0.0;
    for (const auto &[date, log] : sorted_logs)
    {
        std::cout << short_date(date) << "   "
                  << std::fixed << std::setprecision(1) << log.hours << "h   "
                  << log.message << std::endl;
        total += log.hours;
    }

    if (!sorted_logs.empty())
    {
        std::cout << std::string(40, '-') << std::endl;
        std::cout << "Total: " << std::fixed << std::setprecision(1) << total << " hours" << std::endl;
    }

    double expenses_total = ExpenseManager::total(expenses);
    if (!expenses.empty())
    {
        std::cout << std::endl << "Expenses" << std::endl;
        std::cout << std::string(40, '-') << std::endl;
        for (const auto &expense : expenses)
        {
            std::cout << "#" << expense.id << "  " << short_date(expense.date) << "   "
                      << format_currency(expense.amount, currency) << "   " << expense.description;
            if (!expense.receipt_path.empty())
                std::cout << " [receipt]";
            std::cout << std::endl;
        }
        std::cout << std::string(40, '-') << std::endl;
        std::cout << "Expenses: " << format_currency(expenses_total, currency) << std::endl;
    }

    Billing::AmountBreakdown amounts = Billing::calculate_amounts(total, client.hourly_rate, expenses_total);
    std::cout << "Amount: " << format_currency(amounts.subtotal, currency)
              << " (" << format_currency(amounts.total, currency) << " incl. VAT)" << std::endl;
}

void run_invoice(const WlogOptions &opts)
{
    std::string output = InvoiceGenerator::generate(opts.client, opts.month, opts.invoice_date);
    std::cout << "Invoice generated: " << output << std::endl;
}

void run_report(const WlogOptions &opts)
{
    std::string output = WorkLogReport::generate(opts.client, opts.month, opts.invoice_date);
    std::cout << "Work log report generated: " << output << std::endl;
}

void run_mail(const WlogOptions &opts)
{
    AppConfig config = ConfigManager::load();
    ClientData client = ClientManager::load(opts.client);

    bool sender_missing = config.company.sender_name.empty();
    bool contact_missing = client.contact_name.empty() || client.email.empty();

    if ((sender_missing || contact_missing) && !isatty(STDIN_FILENO))
        throw std::runtime_error("Mail details are not set. Run 'wlog " + opts.client +
                                 " --mail' in a terminal once to enter them.");

    std::string month_key = opts.month.empty() ? ClientManager::get_previous_month_key() : opts.month;

    std::string invoice = InvoiceGenerator::generate(opts.client, month_key, opts.invoice_date);
    std::cout << "Invoice generated: " << invoice << std::endl;

    std::string report = WorkLogReport::generate(opts.client, month_key, opts.invoice_date);
    std::cout << "Work log report generated: " << report << std::endl;

    if (sender_missing)
    {
        std::cout << std::endl << "Mail sign-off (asked once):" << std::endl;
        config.company.sender_name = FlowUtils::prompt_required("Your name");
        config.company.website = FlowUtils::prompt("Website (optional)", config.company.website);
        ConfigManager::save(config);
    }

    if (contact_missing)
    {
        std::cout << std::endl << "Mail contact for " << client.name << " (asked once):" << std::endl;
        client.contact_name = FlowUtils::prompt_required("Contact first name", client.contact_name);
        client.email = FlowUtils::prompt_required("Contact email", client.email);
        ClientManager::save(opts.client, client);
    }

    MailDraft draft;
    draft.to = client.email;
    draft.subject = Mail::build_subject(month_key);
    draft.body = Mail::build_body(client.contact_name, month_key,
                                  config.company.sender_name, config.company.website);
    draft.attachments = {invoice, report};

    Mail::open_draft(draft);
    std::cout << "Mail draft opened for " << draft.to << ": " << draft.subject << std::endl;
}
