#include <gtest/gtest.h>
#include <filesystem>
#include <fstream>
#include <hpdf.h>
#include <png.h>
#include <vector>
#include "billing/constants.hpp"
#include "storage/config.hpp"
#include "storage/client.hpp"
#include "storage/expense.hpp"
#include "invoice/generator.hpp"
#include "report/work_log.hpp"
#include "report/receipts.hpp"

namespace fs = std::filesystem;

static void write_receipt_pdf(const std::string &path, int pages)
{
    HPDF_Doc pdf = HPDF_New(nullptr, nullptr);
    HPDF_Font font = HPDF_GetFont(pdf, "Helvetica", nullptr);
    for (int i = 0; i < pages; i++)
    {
        HPDF_Page page = HPDF_AddPage(pdf);
        HPDF_Page_SetFontAndSize(page, font, 12);
        HPDF_Page_BeginText(page);
        HPDF_Page_TextOut(page, 50, 700, ("Receipt page " + std::to_string(i + 1)).c_str());
        HPDF_Page_EndText(page);
    }
    HPDF_SaveToFile(pdf, path.c_str());
    HPDF_Free(pdf);
}

static void write_rgba_png(const std::string &path)
{
    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = 40;
    image.height = 30;
    image.format = PNG_FORMAT_RGBA;
    std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image));
    for (size_t i = 0; i < pixels.size(); i += 4)
    {
        pixels[i] = 200;
        pixels[i + 3] = static_cast<unsigned char>(i % 256);
    }
    png_image_write_to_file(&image, path.c_str(), 0, pixels.data(), 0, nullptr);
}

class ExpenseTest : public ::testing::Test
{
protected:
    std::string test_dir;
    std::string original_cwd;

    void SetUp() override
    {
        test_dir = fs::temp_directory_path() / "wlog_test_expense";
        fs::remove_all(test_dir);
        fs::create_directories(test_dir);
        setenv("HOME", test_dir.c_str(), 1);

        original_cwd = fs::current_path();
        fs::current_path(test_dir);

        AppConfig config;
        config.company.name = "Expense Test Co";
        config.company.tag = "ETC";
        config.company.currency = "EUR";
        ConfigManager::save(config);

        ClientData client;
        client.name = "Expense Client";
        client.address_line1 = "1 Client St";
        client.address_line2 = "Client City";
        client.hourly_rate = 50.0;
        client.payment_term_days = 14;
        client.tag = "ECL";
        client.logs["2026-01"]["2026-01-05"] = {8.0, "Work"};
        ClientManager::save("expenseclient", client);
    }

    void TearDown() override
    {
        fs::current_path(original_cwd);
        fs::remove_all(test_dir);
    }
};

TEST_F(ExpenseTest, AddCopiesReceiptIntoReceiptsDir)
{
    std::string source = test_dir + "/receipt.pdf";
    write_receipt_pdf(source, 1);

    Expense expense = ExpenseManager::add("expenseclient", "2026-01-10", "USB hub", 25.0, source);

    EXPECT_GT(expense.id, 0);
    std::string stored = ExpenseManager::resolve_receipt_path(expense);
    EXPECT_TRUE(fs::exists(stored));
    EXPECT_EQ(fs::path(stored).parent_path(), fs::path(ExpenseManager::get_receipts_dir()) / "expenseclient");

    fs::remove(source);
    EXPECT_TRUE(fs::exists(stored));
}

TEST_F(ExpenseTest, ListFiltersByMonthAndClient)
{
    ExpenseManager::add("expenseclient", "2026-01-10", "Cable", 10.0);
    ExpenseManager::add("expenseclient", "2026-01-20", "Adapter", 15.5);
    ExpenseManager::add("expenseclient", "2026-02-01", "Next month", 99.0);
    ExpenseManager::add("otherclient", "2026-01-10", "Other client", 42.0);

    auto expenses = ExpenseManager::list("expenseclient", "2026-01");
    ASSERT_EQ(expenses.size(), 2u);
    EXPECT_EQ(expenses[0].description, "Cable");
    EXPECT_EQ(expenses[1].description, "Adapter");
    EXPECT_DOUBLE_EQ(ExpenseManager::total(expenses), 25.5);
}

TEST_F(ExpenseTest, RejectsMissingOrUnsupportedReceipt)
{
    EXPECT_THROW(ExpenseManager::add("expenseclient", "2026-01-10", "x", 1.0, test_dir + "/missing.pdf"),
                 std::runtime_error);

    std::string txt = test_dir + "/receipt.txt";
    std::ofstream(txt) << "not a receipt";
    EXPECT_THROW(ExpenseManager::add("expenseclient", "2026-01-10", "x", 1.0, txt), std::runtime_error);

    EXPECT_TRUE(ExpenseManager::list("expenseclient", "2026-01").empty());
}

TEST_F(ExpenseTest, RemoveDeletesExpenseAndStoredReceipt)
{
    std::string source = test_dir + "/receipt.pdf";
    write_receipt_pdf(source, 1);
    Expense expense = ExpenseManager::add("expenseclient", "2026-01-10", "USB hub", 25.0, source);
    std::string stored = ExpenseManager::resolve_receipt_path(expense);

    EXPECT_FALSE(ExpenseManager::remove("otherclient", expense.id));
    EXPECT_TRUE(fs::exists(stored));

    EXPECT_TRUE(ExpenseManager::remove("expenseclient", expense.id));
    EXPECT_FALSE(fs::exists(stored));
    EXPECT_TRUE(ExpenseManager::list("expenseclient", "2026-01").empty());
    EXPECT_TRUE(fs::exists(source));
}

TEST_F(ExpenseTest, ClientSaveKeepsExpenses)
{
    ExpenseManager::add("expenseclient", "2026-01-10", "Cable", 10.0);

    ClientData client = ClientManager::load("expenseclient");
    client.hourly_rate = 60.0;
    ClientManager::save("expenseclient", client);

    EXPECT_EQ(ExpenseManager::list("expenseclient", "2026-01").size(), 1u);
}

TEST(BillingTest, ExpensesAreAddedBeforeVat)
{
    Billing::AmountBreakdown amounts = Billing::calculate_amounts(10.0, 50.0, 100.0);
    EXPECT_DOUBLE_EQ(amounts.subtotal, 600.0);
    EXPECT_DOUBLE_EQ(amounts.vat, 126.0);
    EXPECT_DOUBLE_EQ(amounts.total, 726.0);
}

TEST_F(ExpenseTest, InvoiceWithOnlyExpenses)
{
    ExpenseManager::add("expenseclient", "2026-03-02", "Raspberry Pi 5 with power supply and case for the test rig", 120.0);

    std::string output = InvoiceGenerator::generate("expenseclient", "2026-03");
    EXPECT_TRUE(fs::exists(test_dir + "/" + output));
}

TEST_F(ExpenseTest, InvoiceWithNothingToBillThrows)
{
    EXPECT_THROW(InvoiceGenerator::generate("expenseclient", "2026-04"), std::runtime_error);
}

TEST_F(ExpenseTest, ReportAppendsPdfReceiptPages)
{
    ExpenseManager::add("expenseclient", "2026-01-10", "No receipt", 5.0);
    std::string plain = WorkLogReport::generate("expenseclient", "2026-01");
    int base_pages = Receipts::count_pages(test_dir + "/" + plain);

    std::string source = test_dir + "/receipt.pdf";
    write_receipt_pdf(source, 2);
    ExpenseManager::add("expenseclient", "2026-01-11", "USB hub", 25.0, source);

    std::string output = WorkLogReport::generate("expenseclient", "2026-01");
    EXPECT_EQ(output, plain);
    EXPECT_EQ(Receipts::count_pages(test_dir + "/" + output), base_pages + 2);
}

TEST_F(ExpenseTest, ReportFailsWhenStoredReceiptIsMissing)
{
    std::string source = test_dir + "/receipt.pdf";
    write_receipt_pdf(source, 1);
    Expense expense = ExpenseManager::add("expenseclient", "2026-01-11", "USB hub", 25.0, source);
    fs::remove(ExpenseManager::resolve_receipt_path(expense));

    EXPECT_THROW(WorkLogReport::generate("expenseclient", "2026-01"), std::runtime_error);
    EXPECT_FALSE(fs::exists(test_dir + "/worklog-expenseclient-2026-01.pdf"));
}

TEST_F(ExpenseTest, ReportAddsPageForTransparentPngReceipt)
{
    std::string plain = WorkLogReport::generate("expenseclient", "2026-01");
    int base_pages = Receipts::count_pages(test_dir + "/" + plain);

    std::string source = test_dir + "/screenshot.png";
    write_rgba_png(source);
    EXPECT_NO_THROW(Receipts::check(source));
    ExpenseManager::add("expenseclient", "2026-01-11", "Screenshot receipt", 9.99, source);

    std::string output = WorkLogReport::generate("expenseclient", "2026-01");
    EXPECT_EQ(Receipts::count_pages(test_dir + "/" + output), base_pages + 1);
}

TEST_F(ExpenseTest, CheckRejectsCorruptReceipts)
{
    std::string pdf = test_dir + "/broken.pdf";
    std::string png = test_dir + "/broken.png";
    std::ofstream(pdf) << "garbage";
    std::ofstream(png) << "garbage";

    EXPECT_THROW(Receipts::check(pdf), std::runtime_error);
    EXPECT_THROW(Receipts::check(png), std::runtime_error);
}
