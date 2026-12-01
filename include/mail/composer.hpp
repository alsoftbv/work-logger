#pragma once

#include <string>
#include <vector>

struct MailDraft
{
    std::string to;
    std::string subject;
    std::string body;
    std::vector<std::string> attachments;
};

namespace Mail
{
    std::string month_name(const std::string &month_key);

    std::string build_subject(const std::string &month_key);

    std::string build_body(const std::string &contact_name,
                           const std::string &month_key,
                           const std::string &sender_name,
                           const std::string &website);

    void open_draft(const MailDraft &draft);
}
