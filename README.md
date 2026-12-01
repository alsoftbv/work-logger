# Work Logger

A CLI tool for freelancers to log work hours and generate invoices.

## Features

- Log daily work hours per client
- Generate PDF invoices with VAT calculation
- Generate PDF work log reports
- Open a ready-to-send mail with the invoice and report attached (macOS Mail)
- Bill expenses (things you bought for a client) with receipts attached to the report

## Installation

```bash
cmake -B build
cmake --build build
cp build/bin/wlog ~/.local/bin/
```

## Usage

### Initial Setup

Run `wlog` without arguments to set up your business info:

```bash
wlog
```

### Add a Client

```bash
wlog <client-id>
```

### Log Hours

```bash
wlog <client> <hours> "description"
wlog <client> <hours> "description" <date>   # specific date (YYYY-MM-DD)
wlog <client> <hours>                        # prompts for the description
wlog <client> <hours> <date>                 # same, for a specific date
```

### Bill Expenses

Log something you bought for a client. The amount is excluding VAT; VAT is added on the invoice like for hours.

```bash
wlog <client> <amount> "description" --attach receipt.pdf          # expense with receipt
wlog <client> <amount> "description" 2026-01-15 --attach photo.jpg  # specific date
wlog <client> <amount> "description" --expense                      # expense without receipt
wlog <client> <amount> --attach receipt.pdf                         # prompts for the description
wlog <client> --remove-expense <id>                                 # remove an expense (ids shown by --show)
```

Receipts (PDF, JPEG or PNG) are copied into `~/.wlog/receipts/<client>/`, so the original file can be deleted.
Expenses appear as line items on the invoice and in an Expenses table in the work log report.
The receipts themselves are appended to the end of the report PDF.

### View Logs

```bash
wlog <client> --show                    # current month
wlog <client> --show --month 1          # specific month (January of current year)
wlog <client> --show --month 2026-01    # specific month (January 2026)
wlog <client> --show --today            # today only
```

### Generate Documents

```bash
wlog <client> --invoice                          # invoice (previous month)
wlog <client> --report                           # work log report (previous month)
wlog <client> --invoice --report --month 2026-01 # both for specific month
```

### Mail the Documents

```bash
wlog <client> --mail                 # invoice + report for previous month, opened as a draft in Mail
wlog <client> --mail --month 2026-01 # same, for a specific month
```

`--mail` generates both PDFs and opens a new message in Mail (macOS) addressed to the client's contact,
with the text filled in and both files attached, so you only have to hit send.
The contact's name and email and your sign-off are asked the first time and can be changed with `wlog --setup [client]`.

## Flags

| Flag | Description |
|------|-------------|
| `--show, --list, -s` | Show work logs |
| `--today, -t` | Filter to today only (with --show) |
| `--invoice, -i` | Generate invoice PDF |
| `--report, -r` | Generate work log PDF |
| `--mail` | Generate invoice and report and open a mail draft with both attached |
| `--month, -m` | Specify month (YYYY-MM or just month number) |
| `--expense, -e` | Log an expense (amount excl. VAT) instead of hours |
| `--attach, -a` | Attach a receipt to the expense (implies `--expense`) |
| `--remove-expense` | Remove an expense by id |
| `--setup` | Run business setup |

## Building with Tests

```bash
cmake -B build -DBUILD_TESTING=ON
cmake --build build
ctest --test-dir build
```
