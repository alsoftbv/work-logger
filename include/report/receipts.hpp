#pragma once

#include <string>
#include <vector>

struct ReceiptAttachment
{
    std::string path;
    std::string caption;
};

namespace Receipts
{
    void append(const std::string &base_pdf,
                const std::vector<ReceiptAttachment> &receipts,
                const std::string &output_path);

    void check(const std::string &receipt_path);

    int count_pages(const std::string &pdf_path);
}
