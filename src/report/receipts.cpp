#include "report/receipts.hpp"
#include <pdfio.h>
#include <pdfio-content.h>
#include <png.h>
#include <algorithm>
#include <cctype>
#include <filesystem>
#include <stdexcept>

namespace fs = std::filesystem;

namespace
{
    constexpr double PAGE_WIDTH = 595.0;
    constexpr double PAGE_HEIGHT = 842.0;
    constexpr double MARGIN = 50.0;
    constexpr double CAPTION_SPACE = 30.0;

    bool collect_error(pdfio_file_t *, const char *message, void *data)
    {
        *static_cast<std::string *>(data) = message;
        return true;
    }

    std::string lowercase_extension(const std::string &path)
    {
        std::string ext = fs::path(path).extension().string();
        std::transform(ext.begin(), ext.end(), ext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return ext;
    }

    bool is_pdf(const std::string &path)
    {
        return lowercase_extension(path) == ".pdf";
    }

    pdfio_obj_t *load_png_on_white(pdfio_file_t *out, const std::string &path)
    {
        png_image image{};
        image.version = PNG_IMAGE_VERSION;

        if (!png_image_begin_read_from_file(&image, path.c_str()))
            throw std::runtime_error("Could not read PNG " + path + ": " + image.message);

        image.format = PNG_FORMAT_RGB;
        std::vector<unsigned char> pixels(PNG_IMAGE_SIZE(image));
        png_color white = {255, 255, 255};

        if (!png_image_finish_read(&image, &white, pixels.data(), 0, nullptr))
        {
            std::string message = image.message;
            png_image_free(&image);
            throw std::runtime_error("Could not decode PNG " + path + ": " + message);
        }

        return pdfioFileCreateImageObjFromData(out, pixels.data(), image.width, image.height, 3, nullptr, false, true);
    }

    pdfio_obj_t *load_image(pdfio_file_t *out, const std::string &path, std::string &error)
    {
        pdfio_obj_t *image = lowercase_extension(path) == ".png"
                                 ? load_png_on_white(out, path)
                                 : pdfioFileCreateImageObjFromFile(out, path.c_str(), true);
        if (!image)
            throw std::runtime_error("Could not load receipt image " + path + ": " + error);
        return image;
    }

    class PdfSet
    {
    public:
        ~PdfSet()
        {
            for (auto *file : files_)
                pdfioFileClose(file);
        }

        pdfio_file_t *open(const std::string &path, std::string &error)
        {
            error.clear();
            pdfio_file_t *file = pdfioFileOpen(path.c_str(), nullptr, nullptr, collect_error, &error);
            if (file)
                files_.push_back(file);
            else if (error.empty())
                error = "not a valid PDF file";
            return file;
        }

    private:
        std::vector<pdfio_file_t *> files_;
    };

    void copy_all_pages(pdfio_file_t *out, pdfio_file_t *src, const std::string &path, std::string &error)
    {
        size_t count = pdfioFileGetNumPages(src);
        if (count == 0)
            throw std::runtime_error("Receipt has no pages: " + path);

        for (size_t i = 0; i < count; i++)
        {
            if (!pdfioPageCopy(out, pdfioFileGetPage(src, i)))
                throw std::runtime_error("Could not copy page from " + path + ": " + error);
        }
    }

    void add_image_page(pdfio_file_t *out, const ReceiptAttachment &receipt, std::string &error)
    {
        pdfio_obj_t *image = load_image(out, receipt.path, error);

        pdfio_obj_t *font = pdfioFileCreateFontObjFromBase(out, "Helvetica");
        pdfio_dict_t *dict = pdfioDictCreate(out);
        pdfioPageDictAddImage(dict, "IM1", image);
        pdfioPageDictAddFont(dict, "F1", font);

        pdfio_stream_t *st = pdfioFileCreatePage(out, dict);
        if (!st)
            throw std::runtime_error("Could not create receipt page: " + error);

        if (!receipt.caption.empty())
        {
            pdfioContentSetFillColorGray(st, 0.3);
            pdfioContentTextBegin(st);
            pdfioContentSetTextFont(st, "F1", 10);
            pdfioContentTextMoveTo(st, MARGIN, PAGE_HEIGHT - MARGIN);
            pdfioContentTextShow(st, false, receipt.caption.c_str());
            pdfioContentTextEnd(st);
        }

        double max_w = PAGE_WIDTH - 2 * MARGIN;
        double max_h = PAGE_HEIGHT - 2 * MARGIN - CAPTION_SPACE;
        double img_w = pdfioImageGetWidth(image);
        double img_h = pdfioImageGetHeight(image);
        double scale = std::min({max_w / img_w, max_h / img_h, 1.0});
        double w = img_w * scale;
        double h = img_h * scale;
        double x = MARGIN + (max_w - w) / 2;
        double y = PAGE_HEIGHT - MARGIN - CAPTION_SPACE - h;

        pdfioContentDrawImage(st, "IM1", x, y, w, h);

        if (!pdfioStreamClose(st))
            throw std::runtime_error("Could not write receipt page: " + error);
    }
}

void Receipts::append(const std::string &base_pdf,
                      const std::vector<ReceiptAttachment> &receipts,
                      const std::string &output_path)
{
    std::string error;
    pdfio_rect_t a4 = {0.0, 0.0, PAGE_WIDTH, PAGE_HEIGHT};

    PdfSet sources;
    pdfio_file_t *out = pdfioFileCreate(output_path.c_str(), "1.7", &a4, &a4, collect_error, &error);
    if (!out)
        throw std::runtime_error("Could not create " + output_path + ": " + error);

    try
    {
        pdfio_file_t *base = sources.open(base_pdf, error);
        if (!base)
            throw std::runtime_error("Could not open report: " + error);
        copy_all_pages(out, base, base_pdf, error);

        for (const auto &receipt : receipts)
        {
            if (!fs::exists(receipt.path))
                throw std::runtime_error("Receipt file missing: " + receipt.path);

            if (is_pdf(receipt.path))
            {
                pdfio_file_t *src = sources.open(receipt.path, error);
                if (!src)
                    throw std::runtime_error("Could not open receipt " + receipt.path + ": " + error);
                copy_all_pages(out, src, receipt.path, error);
            }
            else
            {
                add_image_page(out, receipt, error);
            }
        }
    }
    catch (...)
    {
        pdfioFileClose(out);
        std::error_code ec;
        fs::remove(output_path, ec);
        throw;
    }

    if (!pdfioFileClose(out))
    {
        std::error_code ec;
        fs::remove(output_path, ec);
        throw std::runtime_error("Could not write " + output_path + ": " + error);
    }
}

void Receipts::check(const std::string &receipt_path)
{
    std::string error;

    if (is_pdf(receipt_path))
    {
        PdfSet set;
        pdfio_file_t *file = set.open(receipt_path, error);
        if (!file)
            throw std::runtime_error("Could not read receipt PDF " + receipt_path + ": " + error);
        if (pdfioFileGetNumPages(file) == 0)
            throw std::runtime_error("Receipt PDF has no pages: " + receipt_path);
        return;
    }

    pdfio_rect_t a4 = {0.0, 0.0, PAGE_WIDTH, PAGE_HEIGHT};
    auto discard = [](void *, const void *, size_t bytes) -> ssize_t { return static_cast<ssize_t>(bytes); };
    pdfio_file_t *out = pdfioFileCreateOutput(discard, nullptr, "1.7", &a4, &a4, collect_error, &error);
    if (!out)
        throw std::runtime_error("Could not check receipt: " + error);

    try
    {
        load_image(out, receipt_path, error);
    }
    catch (...)
    {
        pdfioFileClose(out);
        throw;
    }
    pdfioFileClose(out);
}

int Receipts::count_pages(const std::string &pdf_path)
{
    std::string error;
    PdfSet set;
    pdfio_file_t *file = set.open(pdf_path, error);
    if (!file)
        throw std::runtime_error("Could not open " + pdf_path + ": " + error);
    return static_cast<int>(pdfioFileGetNumPages(file));
}
