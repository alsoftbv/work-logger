#include "report/work_log.hpp"
#include "report/receipts.hpp"
#include "billing/constants.hpp"
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <algorithm>
#include <stdexcept>
#include <unistd.h>

static void error_handler(HPDF_STATUS error_no, HPDF_STATUS detail_no, void *user_data)
{
    throw std::runtime_error("PDF error: " + std::to_string(error_no) + ", detail: " + std::to_string(detail_no));
}

WorkLogPDFBuilder::WorkLogPDFBuilder(const WorkLogReportData &data) : data_(data)
{
    pdf_ = HPDF_New(error_handler, nullptr);
    if (!pdf_)
    {
        throw std::runtime_error("Could not create PDF document");
    }

    HPDF_SetCompressionMode(pdf_, HPDF_COMP_ALL);

    page_ = HPDF_AddPage(pdf_);
    HPDF_Page_SetSize(page_, HPDF_PAGE_SIZE_A4, HPDF_PAGE_PORTRAIT);

    font_ = HPDF_GetFont(pdf_, "Helvetica", "WinAnsiEncoding");
    font_bold_ = HPDF_GetFont(pdf_, "Helvetica-Bold", "WinAnsiEncoding");
}

WorkLogPDFBuilder::~WorkLogPDFBuilder()
{
    if (pdf_)
    {
        HPDF_Free(pdf_);
    }
}

void WorkLogPDFBuilder::build()
{
    float y = draw_header() - 37;
    if (!data_.entries.empty())
        y = draw_work_log_table(y) - 20;
    if (!data_.expenses.empty())
        y = draw_expenses_table(y) - 20;
    draw_summary(y);
}

void WorkLogPDFBuilder::save(const std::string &output_path)
{
    HPDF_SaveToFile(pdf_, output_path.c_str());
}

float WorkLogPDFBuilder::draw_header()
{
    float y = PAGE_HEIGHT - MARGIN;

    HPDF_Page_SetFontAndSize(page_, font_bold_, 24);
    HPDF_Page_BeginText(page_);
    HPDF_Page_TextOut(page_, MARGIN, y, "Work Log Report");
    HPDF_Page_EndText(page_);

    y -= 35;
    HPDF_Page_SetFontAndSize(page_, font_, 12);
    HPDF_Page_SetRGBFill(page_, 0.3f, 0.3f, 0.3f);
    HPDF_Page_BeginText(page_);
    std::string client_line = "Client: " + data_.client_name;
    HPDF_Page_TextOut(page_, MARGIN, y, client_line.c_str());
    HPDF_Page_EndText(page_);

    y -= 18;
    HPDF_Page_BeginText(page_);
    std::string month_line = "Period: " + data_.month;
    HPDF_Page_TextOut(page_, MARGIN, y, month_line.c_str());
    HPDF_Page_EndText(page_);

    if (!data_.date.empty())
    {
        y -= 18;
        HPDF_Page_BeginText(page_);
        std::string date_line = "Date: " + format_date(data_.date);
        HPDF_Page_TextOut(page_, MARGIN, y, date_line.c_str());
        HPDF_Page_EndText(page_);
    }

    HPDF_Page_SetRGBFill(page_, 0, 0, 0);
    return y;
}

void WorkLogPDFBuilder::draw_table_header(float y, const char *value_label, const char *text_label)
{
    float col1 = MARGIN;
    float col2 = 180;
    float col3 = 250;

    HPDF_Page_SetRGBFill(page_, 0.95f, 0.6f, 0.1f);
    draw_rounded_rect(MARGIN, y - 8, PAGE_WIDTH - 2 * MARGIN, 28, 5);

    HPDF_Page_SetRGBFill(page_, 1, 1, 1);
    HPDF_Page_SetFontAndSize(page_, font_bold_, 10);
    HPDF_Page_BeginText(page_);
    HPDF_Page_TextOut(page_, col1 + 15, y + 2, "Date");
    HPDF_Page_TextOut(page_, col2, y + 2, value_label);
    HPDF_Page_TextOut(page_, col3, y + 2, text_label);
    HPDF_Page_EndText(page_);
}

float WorkLogPDFBuilder::add_new_page()
{
    page_ = HPDF_AddPage(pdf_);
    HPDF_Page_SetSize(page_, HPDF_PAGE_SIZE_A4, HPDF_PAGE_PORTRAIT);
    return PAGE_HEIGHT - MARGIN;
}

float WorkLogPDFBuilder::draw_table(float y, const std::vector<TableRow> &rows, const char *value_label, const char *text_label)
{
    float col1 = MARGIN;
    float col2 = 180;
    float col3 = 250;
    float desc_max_width = PAGE_WIDTH - MARGIN - col3;
    float line_height = 14;
    float row_padding = 16;
    float min_y = MARGIN + 20;

    draw_table_header(y, value_label, text_label);
    y -= 28;

    HPDF_Page_SetFontAndSize(page_, font_, 10);

    bool alternate = false;
    for (const auto &row : rows)
    {
        std::vector<std::string> lines = wrap_text(row.text, desc_max_width);
        int num_lines = std::max(1, static_cast<int>(lines.size()));
        float row_height = num_lines * line_height + row_padding;

        if (y - row_height < min_y)
        {
            y = add_new_page();
            draw_table_header(y, value_label, text_label);
            y -= 28;
        }

        if (alternate)
        {
            HPDF_Page_SetRGBFill(page_, 0.95f, 0.95f, 0.95f);
            draw_rounded_rect(MARGIN, y - row_height + line_height + 6, PAGE_WIDTH - 2 * MARGIN, row_height, 4);
        }
        alternate = !alternate;

        HPDF_Page_SetRGBFill(page_, 0, 0, 0);
        HPDF_Page_SetFontAndSize(page_, font_, 10);
        HPDF_Page_BeginText(page_);
        HPDF_Page_TextOut(page_, col1 + 15, y, format_date(row.date).c_str());
        HPDF_Page_TextOut(page_, col2, y, row.value.c_str());

        float text_y = y;
        for (const auto &line : lines)
        {
            HPDF_Page_TextOut(page_, col3, text_y, line.c_str());
            text_y -= line_height;
        }
        HPDF_Page_EndText(page_);

        y -= row_height;
    }

    return y;
}

float WorkLogPDFBuilder::draw_work_log_table(float y)
{
    std::vector<TableRow> rows;
    for (const auto &entry : data_.entries)
    {
        std::ostringstream hours_ss;
        hours_ss << std::fixed << std::setprecision(1) << entry.hours;
        rows.push_back({entry.date, hours_ss.str(), entry.message});
    }
    return draw_table(y, rows, "Hours", "Description");
}

float WorkLogPDFBuilder::draw_expenses_table(float y)
{
    if (y - 90 < MARGIN + 20)
        y = add_new_page();

    HPDF_Page_SetRGBFill(page_, 0, 0, 0);
    HPDF_Page_SetFontAndSize(page_, font_bold_, 14);
    HPDF_Page_BeginText(page_);
    HPDF_Page_TextOut(page_, MARGIN, y, "Expenses");
    HPDF_Page_EndText(page_);
    y -= 30;

    std::vector<TableRow> rows;
    for (const auto &expense : data_.expenses)
    {
        std::string text = expense.description.empty() ? "Expense" : expense.description;
        if (!expense.receipt_path.empty())
            text += " (receipt attached)";
        rows.push_back({expense.date, format_currency(expense.amount), text});
    }
    return draw_table(y, rows, "Amount", "Description");
}

void WorkLogPDFBuilder::draw_summary(float y)
{
    float col2 = 380;
    float col3 = 480;

    struct Line
    {
        std::string label;
        std::string value;
    };

    std::ostringstream hours_ss;
    hours_ss << std::fixed << std::setprecision(1) << data_.total_hours;

    std::vector<Line> lines = {
        {"Total Hours:", hours_ss.str()},
        {"Hourly Rate:", format_currency(data_.hourly_rate)},
    };
    if (!data_.expenses.empty())
    {
        lines.push_back({"Hours:", format_currency(data_.hours_amount)});
        lines.push_back({"Expenses:", format_currency(data_.expenses_total)});
    }
    lines.push_back({"Subtotal:", format_currency(data_.subtotal)});
    lines.push_back({"VAT (21%):", format_currency(data_.vat)});

    float box_height = 18 * lines.size() + 44;
    if (y - box_height < MARGIN)
        y = add_new_page() - 30;

    HPDF_Page_SetRGBFill(page_, 0.95f, 0.95f, 0.95f);
    draw_rounded_rect(col2 - 20, y - box_height + 20, PAGE_WIDTH - MARGIN - col2 + 20, box_height, 5);

    HPDF_Page_SetRGBFill(page_, 0, 0, 0);
    HPDF_Page_SetFontAndSize(page_, font_, 10);
    for (const auto &line : lines)
    {
        HPDF_Page_BeginText(page_);
        HPDF_Page_TextOut(page_, col2, y, line.label.c_str());
        HPDF_Page_TextOut(page_, col3, y, line.value.c_str());
        HPDF_Page_EndText(page_);
        y -= 18;
    }

    HPDF_Page_SetFontAndSize(page_, font_bold_, 11);
    HPDF_Page_BeginText(page_);
    HPDF_Page_TextOut(page_, col2, y, "Total:");
    HPDF_Page_TextOut(page_, col3, y, format_currency(data_.total).c_str());
    HPDF_Page_EndText(page_);
}

void WorkLogPDFBuilder::draw_rounded_rect(float x, float y, float width, float height, float radius)
{
    HPDF_Page_MoveTo(page_, x + radius, y);
    HPDF_Page_LineTo(page_, x + width - radius, y);
    HPDF_Page_CurveTo(page_, x + width, y, x + width, y, x + width, y + radius);
    HPDF_Page_LineTo(page_, x + width, y + height - radius);
    HPDF_Page_CurveTo(page_, x + width, y + height, x + width, y + height, x + width - radius, y + height);
    HPDF_Page_LineTo(page_, x + radius, y + height);
    HPDF_Page_CurveTo(page_, x, y + height, x, y + height, x, y + height - radius);
    HPDF_Page_LineTo(page_, x, y + radius);
    HPDF_Page_CurveTo(page_, x, y, x, y, x + radius, y);
    HPDF_Page_Fill(page_);
}

std::string WorkLogPDFBuilder::format_currency(double amount)
{
    std::ostringstream oss;
    if (data_.currency == "EUR")
    {
        oss << "\x80 " << std::fixed << std::setprecision(2) << amount;
    }
    else if (data_.currency == "USD")
    {
        oss << "$ " << std::fixed << std::setprecision(2) << amount;
    }
    else if (data_.currency == "GBP")
    {
        oss << "\xA3 " << std::fixed << std::setprecision(2) << amount;
    }
    else
    {
        oss << data_.currency << " " << std::fixed << std::setprecision(2) << amount;
    }
    return oss.str();
}

std::vector<std::string> WorkLogPDFBuilder::wrap_text(const std::string &text, float max_width)
{
    std::vector<std::string> lines;
    std::string current_line;
    std::istringstream words_stream(text);
    std::string word;

    while (words_stream >> word)
    {
        std::string test_line = current_line.empty() ? word : current_line + " " + word;
        float width = HPDF_Page_TextWidth(page_, test_line.c_str());

        if (width <= max_width)
        {
            current_line = test_line;
        }
        else
        {
            if (!current_line.empty())
            {
                lines.push_back(current_line);
            }
            current_line = word;
        }
    }

    if (!current_line.empty())
    {
        lines.push_back(current_line);
    }

    return lines;
}

std::string WorkLogPDFBuilder::format_date(const std::string &date)
{
    std::tm tm = {};
    std::istringstream ss(date);
    ss >> std::get_time(&tm, "%Y-%m-%d");

    std::ostringstream oss;
    oss << std::put_time(&tm, "%b %d, %Y");
    return oss.str();
}

WorkLogReportData WorkLogReport::prepare_data(const std::string &client_id, const std::string &month, const std::string &invoice_date)
{
    AppConfig config = ConfigManager::load();
    ClientData client = ClientManager::load(client_id);

    std::string month_key = month.empty() ? ClientManager::get_previous_month_key() : month;

    WorkLogReportData data;
    data.client_name = client.name;
    data.month = month_key;
    data.date = invoice_date;
    data.currency = config.company.currency;
    data.hourly_rate = client.hourly_rate;
    data.total_hours = 0;

    if (client.logs.count(month_key))
    {
        std::vector<std::pair<std::string, WorkLog>> sorted_logs;
        for (const auto &[date, log] : client.logs.at(month_key))
        {
            sorted_logs.push_back({date, log});
        }

        std::sort(sorted_logs.begin(), sorted_logs.end(),
                  [](const auto &a, const auto &b)
                  { return a.first < b.first; });

        for (const auto &[date, log] : sorted_logs)
        {
            WorkLogEntry entry;
            entry.date = date;
            entry.hours = log.hours;
            entry.message = log.message;
            data.entries.push_back(entry);
            data.total_hours += log.hours;
        }
    }

    data.expenses = ExpenseManager::list(client_id, month_key);
    data.expenses_total = ExpenseManager::total(data.expenses);
    data.hours_amount = data.total_hours * data.hourly_rate;

    Billing::AmountBreakdown amounts = Billing::calculate_amounts(data.total_hours, data.hourly_rate, data.expenses_total);
    data.subtotal = amounts.subtotal;
    data.vat = amounts.vat;
    data.total = amounts.total;

    return data;
}

std::string WorkLogReport::generate(const std::string &client_id, const std::string &month, const std::string &invoice_date)
{
    if (!ClientManager::client_exists(client_id))
    {
        throw std::runtime_error("Client not found: " + client_id);
    }

    WorkLogReportData data = prepare_data(client_id, month, invoice_date);

    if (data.entries.empty() && data.expenses.empty())
    {
        throw std::runtime_error("No work logs or expenses found for " + data.month);
    }

    std::string output_path = "worklog-" + client_id + "-" + data.month + ".pdf";

    std::vector<ReceiptAttachment> receipts;
    for (const auto &expense : data.expenses)
    {
        if (expense.receipt_path.empty())
            continue;
        std::ostringstream amount;
        amount << std::fixed << std::setprecision(2) << expense.amount;
        receipts.push_back({ExpenseManager::resolve_receipt_path(expense),
                            "Receipt: " + expense.date + " - " + expense.description +
                                " - " + data.currency + " " + amount.str()});
    }

    WorkLogPDFBuilder builder(data);
    builder.build();

    if (receipts.empty())
    {
        builder.save(output_path);
        return output_path;
    }

    std::filesystem::path base_path = std::filesystem::temp_directory_path() /
                                      ("wlog_report_" + std::to_string(getpid()) + ".pdf");
    builder.save(base_path.string());

    try
    {
        Receipts::append(base_path.string(), receipts, output_path);
    }
    catch (...)
    {
        std::filesystem::remove(base_path);
        throw;
    }
    std::filesystem::remove(base_path);

    return output_path;
}
