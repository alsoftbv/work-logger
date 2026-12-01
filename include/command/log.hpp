#pragma once

#include <string>

struct WlogOptions
{
    std::string client;
    double hours = 0.0;
    std::string message;
    bool message_set = false;
    std::string day;
    std::string month;
    std::string invoice_date;
    bool setup = false;
    bool invoice = false;
    bool report = false;
    bool mail = false;
    bool show = false;
    bool today_only = false;
    bool expense = false;
    std::string attach;
    int remove_expense = 0;
};

void run_setup();
void run_client_setup(const std::string &client);
void run_log(const WlogOptions &opts);
void run_expense(const WlogOptions &opts);
void run_remove_expense(const WlogOptions &opts);
void run_show(const WlogOptions &opts);
void run_invoice(const WlogOptions &opts);
void run_report(const WlogOptions &opts);
void run_mail(const WlogOptions &opts);
