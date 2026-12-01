#include "mail/composer.hpp"
#include <filesystem>
#include <iomanip>
#include <sstream>
#include <stdexcept>

#ifdef __APPLE__
#include <spawn.h>
#include <sys/wait.h>

extern char **environ;

static const char *COMPOSE_SCRIPT = R"(on run argv
    set theFiles to {}
    repeat with i from 4 to (count of argv)
        set end of theFiles to POSIX file (item i of argv)
    end repeat
    tell application "Mail"
        set theMessage to make new outgoing message with properties {subject:(item 2 of argv), content:(item 3 of argv) & linefeed & linefeed, visible:true}
        tell theMessage
            make new to recipient at end of to recipients with properties {address:(item 1 of argv)}
            tell content
                repeat with i from 1 to (count of theFiles)
                    make new attachment with properties {file name:(item i of theFiles)} at after the last paragraph
                end repeat
            end tell
        end tell
        activate
    end tell
end run)";
#endif

std::string Mail::month_name(const std::string &month_key)
{
    std::tm tm = {};
    std::istringstream ss(month_key + "-01");
    ss >> std::get_time(&tm, "%Y-%m-%d");
    if (ss.fail())
        return month_key;

    std::ostringstream oss;
    oss << std::put_time(&tm, "%B");
    return oss.str();
}

std::string Mail::build_subject(const std::string &month_key)
{
    std::string name = month_name(month_key);
    if (name == month_key)
        return "Invoice and work report - " + month_key;
    return "Invoice and work report - " + name + " " + month_key.substr(0, 4);
}

std::string Mail::build_body(const std::string &contact_name,
                             const std::string &month_key,
                             const std::string &sender_name,
                             const std::string &website)
{
    std::string body = "Hello " + contact_name + ",\n\n"
                       "I'm sending the payment invoice and the work report for " +
                       month_name(month_key) + " attached.\n\n"
                       "Kind regards,\n" +
                       sender_name;
    if (!website.empty())
        body += "\n" + website;
    return body;
}

void Mail::open_draft(const MailDraft &draft)
{
#ifdef __APPLE__
    std::vector<std::string> args = {"osascript", "-e", COMPOSE_SCRIPT, draft.to, draft.subject, draft.body};
    for (const auto &attachment : draft.attachments)
    {
        if (!std::filesystem::is_regular_file(attachment))
            throw std::runtime_error("Attachment not found: " + attachment);
        args.push_back(std::filesystem::absolute(attachment).string());
    }

    std::vector<char *> argv;
    for (auto &arg : args)
        argv.push_back(arg.data());
    argv.push_back(nullptr);

    pid_t pid = 0;
    if (posix_spawnp(&pid, "osascript", nullptr, nullptr, argv.data(), environ) != 0)
        throw std::runtime_error("Could not run osascript to open Mail");

    int status = 0;
    if (waitpid(pid, &status, 0) < 0 || !WIFEXITED(status) || WEXITSTATUS(status) != 0)
        throw std::runtime_error("Mail did not open the draft (osascript failed)");
#else
    (void)draft;
    throw std::runtime_error("--mail is only supported on macOS");
#endif
}
