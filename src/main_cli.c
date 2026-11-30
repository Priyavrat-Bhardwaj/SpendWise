#include "spendwise.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define CLR_RESET   "\x1b[0m"
#define CLR_BOLD    "\x1b[1m"
#define CLR_DIM     "\x1b[2m"
#define CLR_CYAN    "\x1b[36m"
#define CLR_GREEN   "\x1b[32m"
#define CLR_YELLOW  "\x1b[33m"
#define CLR_RED     "\x1b[31m"
#define CLR_WHITE   "\x1b[97m"

static void enable_terminal_styling(void) {
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    HANDLE hOut = GetStdHandle(STD_OUTPUT_HANDLE);
    if (hOut != INVALID_HANDLE_VALUE) {
        DWORD mode = 0;
        if (GetConsoleMode(hOut, &mode)) {
            SetConsoleMode(hOut, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
        }
    }
}

static void read_line(char *buf, size_t size) {
    if (fgets(buf, (int)size, stdin) == NULL) { buf[0] = '\0'; return; }
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = '\0';
}

static int read_int(const char *prompt, int fallback) {
    char buf[64];
    printf("%s", prompt);
    read_line(buf, sizeof(buf));
    if (buf[0] == '\0') return fallback;
    char *end = NULL;
    long val = strtol(buf, &end, 10);
    return (end == buf) ? fallback : (int)val;
}

static float read_float(const char *prompt, float fallback) {
    char buf[64];
    printf("%s", prompt);
    read_line(buf, sizeof(buf));
    if (buf[0] == '\0') return fallback;
    char *end = NULL;
    float val = strtof(buf, &end);
    return (end == buf) ? fallback : val;
}

static void pause_enter(void) {
    char dummy[8];
    printf("\n%sPress Enter to continue...%s", CLR_DIM, CLR_RESET);
    read_line(dummy, sizeof(dummy));
}

static const char *status_color(BudgetStatus status) {
    switch (status) {
        case STATUS_ON_TRACK:     return CLR_GREEN;
        case STATUS_CAUTION:      return CLR_YELLOW;
        case STATUS_OVERSPENDING: return CLR_RED;
        default:                  return CLR_WHITE;
    }
}

static const char *cur_sym(const ExpenseStore *store) {
    return (store->profile.currency_symbol[0] != '\0') ? store->profile.currency_symbol : "Rs.";
}

static void setup_profile_flow(ExpenseStore *store) {
    printf("\n%s%s=== SpendWise: Profile Setup ===%s\n", CLR_BOLD, CLR_CYAN, CLR_RESET);
    char fn[24] = "", ln[24] = "", em[64] = "", ph[24] = "";

    printf("First Name (required): ");
    read_line(fn, sizeof(fn));
    if (fn[0] == '\0') snprintf(fn, sizeof(fn), "User");

    printf("Last Name: ");
    read_line(ln, sizeof(ln));

    printf("Email ID (optional): ");
    read_line(em, sizeof(em));

    printf("Phone Number (optional): ");
    read_line(ph, sizeof(ph));

    printf("\nSelect Country (auto-selects currency):\n");
    for (int i = 0; i < MAX_COUNTRIES; i++) {
        printf("  %2d. %s (%s %s)\n", i + 1,
               SPENDWISE_COUNTRIES[i].country,
               SPENDWISE_COUNTRIES[i].currency_code,
               SPENDWISE_COUNTRIES[i].currency_symbol);
    }
    int cIdx = read_int("Country number [1]: ", 1) - 1;
    if (cIdx < 0 || cIdx >= MAX_COUNTRIES) cIdx = 0;

    printf("\nSelect Minimalist Avatar:\n");
    for (int i = 0; i < MAX_AVATARS; i++) {
        printf("  %2d. %s\n", i + 1, SPENDWISE_AVATARS[i]);
    }
    int avIdx = read_int("Avatar number [1]: ", 1) - 1;
    if (avIdx < 0 || avIdx >= MAX_AVATARS) avIdx = 0;

    sw_set_profile(store, fn, ln, em, ph,
                   SPENDWISE_COUNTRIES[cIdx].country,
                   avIdx, store->profile.accent_theme);
    sw_save_store(store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
    printf("%sProfile saved! Detected currency: %s (%s).%s\n",
           CLR_GREEN, store->profile.currency_code, store->profile.currency_symbol, CLR_RESET);
}

static void print_dashboard_summary(const ExpenseStore *store) {
    SpendingAnalytics a;
    sw_compute_analytics(store, store->budget.active_month, &a);

    const char *sym = cur_sym(store);
    char month_title[32], full_name[64];
    sw_format_month_title(store->budget.active_month, month_title, sizeof(month_title));
    sw_format_full_name(&store->profile, full_name, sizeof(full_name));

    const int bar_width = 20;
    int filled = (int)((a.budget_used_pct / 100.0f) * bar_width + 0.5f);
    if (filled < 0) filled = 0;
    if (filled > bar_width) filled = bar_width;

    const char *sc = status_color(a.status);

    printf("\n%s%s============== SPENDWISE ==============%s\n", CLR_BOLD, CLR_CYAN, CLR_RESET);
    if (store->profile.is_configured) {
        printf(" %s | %s (%s)\n", full_name, store->profile.country, store->profile.currency_code);
    }
    printf("\n          %s%s SUMMARY%s\n\n", CLR_BOLD, month_title, CLR_RESET);

    if (!a.allowance_set) {
        printf("%sMonthly Allowance: NOT SET YET (Day %d of %d, %d days remaining)%s\n",
               CLR_YELLOW, a.current_day, a.days_in_month, a.days_remaining, CLR_RESET);
        printf("%-20s %s %9.2f\n", "Spent So Far", sym, a.total_spent);
    } else {
        printf("%-20s %s %9.2f\n", "Monthly Allowance", sym, a.monthly_budget);
        printf("%-20s %s %9.2f\n", "Spent", sym, a.total_spent);
        printf("%-20s %s %9.2f\n\n", "Remaining", sym, a.remaining_balance);
        printf("%-20s %8.1f%%\n\n", "Budget Used", a.budget_used_pct);

        printf("%s[", sc);
        for (int i = 0; i < bar_width; i++) {
            printf("%s", (i < filled) ? "\xE2\x96\x88" : "\xE2\x96\x91");
        }
        printf("]%s\n\n", CLR_RESET);
    }

    printf("%s------------- BY CATEGORY -------------%s\n\n", CLR_DIM, CLR_RESET);
    for (int i = 0; i < a.category_count; i++) {
        if (a.categories[i].total > 0.0f) {
            printf("%-18s %s %8.2f (%4.1f%%)\n",
                   a.categories[i].category, sym, a.categories[i].total, a.categories[i].percentage);
        }
    }

    printf("\n%s---------------------------------------%s\n\n", CLR_DIM, CLR_RESET);
    printf("Highest Spending : %s%s%s\n", CLR_BOLD, a.highest_category, CLR_RESET);
    printf("Days Remaining   : %d / %d (Day %d)\n", a.days_remaining, a.days_in_month, a.current_day);
    printf("Safe Daily Limit : %s%s %.2f / day%s\n", CLR_CYAN, sym, a.safe_daily_limit, CLR_RESET);
    printf("Daily Average    : %s %.2f / day\n", sym, a.avg_daily_spend);
    printf("\nSTATUS: %s%s %s%s\n", sc, (a.status == STATUS_ON_TRACK) ? "\xE2\x9C\x93" : "!", sw_status_label(a.status), CLR_RESET);
    printf("%s%s%s\n", sc, a.alert_message, CLR_RESET);
    printf("%s=======================================%s\n", CLR_CYAN, CLR_RESET);
}

static void print_expense_table(const ExpenseStore *store, const Expense *list, int count) {
    if (count == 0) {
        printf("\n%sNo expenses recorded yet.%s\n", CLR_YELLOW, CLR_RESET);
        return;
    }
    const char *sym = cur_sym(store);
    float total = 0.0f;
    printf("\n%s%-4s %-12s %-15s %-13s %s%s\n",
           CLR_BOLD, "ID", "Date", "Category", "Amount", "Description", CLR_RESET);
    printf("--------------------------------------------------------------------------\n");
    for (int i = 0; i < count; i++) {
        printf("%-4d %-12s %-15s %s%9.2f %s\n",
               list[i].id, list[i].date, list[i].category, sym, list[i].amount, list[i].description);
        total += list[i].amount;
    }
    printf("--------------------------------------------------------------------------\n");
    printf("Showing %d transaction(s) | Total: %s%s %.2f%s\n", count, CLR_CYAN, sym, total, CLR_RESET);
}

static void choose_category_prompt(char *out_cat, size_t out_size, const char *default_cat) {
    printf("\nCategories:\n");
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        printf("  %d. %s\n", i + 1, SPENDWISE_CATEGORIES[i]);
    }
    int choice = read_int("Select category number (Enter for default): ", 0);
    if (choice >= 1 && choice <= MAX_CATEGORIES) {
        snprintf(out_cat, out_size, "%s", SPENDWISE_CATEGORIES[choice - 1]);
    } else if (default_cat && default_cat[0]) {
        snprintf(out_cat, out_size, "%s", default_cat);
    } else {
        snprintf(out_cat, out_size, "Food");
    }
}

static void handle_add_expense(ExpenseStore *store) {
    char date[12], category[20], description[50], default_date[12];
    snprintf(default_date, sizeof(default_date), "%s-%02d",
             store->budget.active_month, store->budget.current_day);

    printf("\n%s--- Add New Expense ---%s\n", CLR_BOLD, CLR_RESET);
    printf("Date YYYY-MM-DD (Enter for today %s): ", default_date);
    read_line(date, sizeof(date));
    if (date[0] == '\0') snprintf(date, sizeof(date), "%s", default_date);
    if (!sw_is_valid_date(date)) {
        printf("%sInvalid date format! Use YYYY-MM-DD.%s\n", CLR_RED, CLR_RESET);
        return;
    }

    choose_category_prompt(category, sizeof(category), "Food");
    printf("Description: ");
    read_line(description, sizeof(description));

    char amtPrompt[40];
    snprintf(amtPrompt, sizeof(amtPrompt), "Amount (%s): ", cur_sym(store));
    float amount = read_float(amtPrompt, -1.0f);
    if (amount <= 0.0f) {
        printf("%sAmount must be greater than 0.%s\n", CLR_RED, CLR_RESET);
        return;
    }

    int new_id = 0;
    if (sw_add_expense(store, date, category, description, amount, &new_id)) {
        sw_save_store(store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
        printf("%sExpense #%d added and saved!%s\n", CLR_GREEN, new_id, CLR_RESET);
    }
}

static void handle_set_allowance(ExpenseStore *store) {
    char mTitle[32];
    sw_format_month_title(store->budget.active_month, mTitle, sizeof(mTitle));
    int dim = sw_days_in_month_str(store->budget.active_month);
    int rem = dim - store->budget.current_day + 1;
    if (rem < 1) rem = 1;

    printf("\n%s--- Set Allowance for %s ---%s\n", CLR_BOLD, mTitle, CLR_RESET);
    printf("Today is Day %d of %d (%d days remaining in month).\n", store->budget.current_day, dim, rem);
    char prompt[64], savPrompt[64];
    snprintf(prompt, sizeof(prompt), "Monthly Allowance (%s): ", cur_sym(store));
    float amt = read_float(prompt, -1.0f);
    snprintf(savPrompt, sizeof(savPrompt), "Optional Savings Goal (%s, 0 for none): ", cur_sym(store));
    float sav = read_float(savPrompt, 0.0f);
    if (sav < 0.0f) sav = 0.0f;
    if (sw_set_monthly_allowance_with_goal(store, amt, sav)) {
        sw_save_store(store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
        float spendable = amt - ((sav < amt) ? sav : 0.0f);
        printf("%sAllowance set! Safe daily limit = %s %.2f/day.%s\n",
               CLR_GREEN, cur_sym(store), spendable / (float)rem, CLR_RESET);
    } else {
        printf("%sInvalid amount.%s\n", CLR_RED, CLR_RESET);
    }
}

int main(void) {
    enable_terminal_styling();

    ExpenseStore store;
    sw_load_store(&store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
    if (!store.profile.is_configured) {
        setup_profile_flow(&store);
    }

    int running = 1;
    while (running) {
        char fullN[64];
        sw_format_full_name(&store.profile, fullN, sizeof(fullN));
        printf("\n%s%s=== SpendWise: Spend Smarter, Live Lighter ===%s\n",
               CLR_BOLD, CLR_CYAN, CLR_RESET);
        printf("User: %s (%s) | Month: %s | Day: %d | Allowance: %s %.0f | Txns: %d\n",
               fullN, store.profile.currency_code,
               store.budget.active_month, store.budget.current_day,
               cur_sym(&store), store.budget.monthly_budget, store.count);
        printf("-------------------------------------------------\n");
        printf(" 1. Dashboard & Safe Daily Spending Limit\n");
        printf(" 2. Set / Update Monthly Allowance\n");
        printf(" 3. Add Expense\n");
        printf(" 4. View Expense History\n");
        printf(" 5. Search Expenses\n");
        printf(" 6. Edit Expense\n");
        printf(" 7. Delete Expense\n");
        printf(" 8. Edit User Profile\n");
        printf(" 9. Export Monthly Summary Report (.txt)\n");
        printf("10. Export CSV Ledger (.csv)\n");
        printf(" 0. Save & Exit\n");
        printf("-------------------------------------------------\n");

        int choice = read_int("Choose an option: ", -1);
        switch (choice) {
            case 1: print_dashboard_summary(&store); pause_enter(); break;
            case 2: handle_set_allowance(&store); pause_enter(); break;
            case 3: handle_add_expense(&store); pause_enter(); break;
            case 4: {
                Expense list[MAX_EXPENSES];
                int n = sw_filter_expenses(&store, "ALL", "ALL", NULL, list, MAX_EXPENSES);
                sw_sort_expenses(list, n, SORT_BY_DATE, SORT_DESC);
                print_expense_table(&store, list, n);
                pause_enter();
                break;
            }
            case 5: {
                char q[50] = "";
                printf("Keyword: ");
                read_line(q, sizeof(q));
                Expense list[MAX_EXPENSES];
                int n = sw_filter_expenses(&store, "ALL", "ALL", q, list, MAX_EXPENSES);
                print_expense_table(&store, list, n);
                pause_enter();
                break;
            }
            case 6: {
                int id = read_int("Expense ID to edit: ", -1);
                Expense *e = sw_find_expense_by_id(&store, id);
                if (!e) { printf("Not found.\n"); }
                else {
                    char desc[50];
                    printf("New description (Enter to keep '%s'): ", e->description);
                    read_line(desc, sizeof(desc));
                    if (desc[0] == '\0') snprintf(desc, sizeof(desc), "%s", e->description);
                    float amt = read_float("New amount: ", e->amount);
                    sw_edit_expense(&store, id, e->date, e->category, desc, amt);
                    sw_save_store(&store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
                }
                pause_enter();
                break;
            }
            case 7: {
                int id = read_int("Expense ID to delete: ", -1);
                if (sw_delete_expense(&store, id)) {
                    sw_save_store(&store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
                    printf("%sDeleted.%s\n", CLR_GREEN, CLR_RESET);
                } else { printf("Not found.\n"); }
                pause_enter();
                break;
            }
            case 8: setup_profile_flow(&store); pause_enter(); break;
            case 9: {
                SpendingAnalytics a;
                sw_compute_analytics(&store, store.budget.active_month, &a);
                char path[128];
                snprintf(path, sizeof(path), "%s/SpendWise_Report_%s.txt", REPORTS_DIR, store.budget.active_month);
                if (sw_export_monthly_report(&store, &a, path)) {
                    printf("%sExported report to %s%s\n", CLR_GREEN, path, CLR_RESET);
                }
                pause_enter();
                break;
            }
            case 10: {
                char path[128];
                snprintf(path, sizeof(path), "%s/SpendWise_Transactions_%s.csv", REPORTS_DIR, store.budget.active_month);
                if (sw_export_csv(&store, store.budget.active_month, path)) {
                    printf("%sExported CSV ledger to %s%s\n", CLR_GREEN, path, CLR_RESET);
                }
                pause_enter();
                break;
            }
            case 0:
                sw_save_store(&store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
                running = 0;
                break;
            default:
                printf("%sInvalid choice.%s\n", CLR_RED, CLR_RESET);
                break;
        }
    }
    return 0;
}
