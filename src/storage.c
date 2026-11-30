#include "spendwise.h"

#include <direct.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int sw_ensure_directories(void) {
    _mkdir(DATA_DIR);
    _mkdir(REPORTS_DIR);
    return 1;
}

static void strip_eol(char *line) {
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        line[--len] = '\0';
    }
}

static void copy_bounded(char *dst, size_t dst_size, const char *src) {
    if (!dst || dst_size == 0) return;
    if (!src) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (i + 1 < dst_size && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

int sw_save_store(const ExpenseStore *store, const char *expenses_path,
                  const char *budget_path, const char *profile_path) {
    if (store == NULL || expenses_path == NULL || budget_path == NULL || profile_path == NULL) {
        return 0;
    }
    sw_ensure_directories();

    FILE *pf = fopen(profile_path, "w");
    if (pf == NULL) return 0;
    fprintf(pf, "is_configured=%d\n", store->profile.is_configured);
    fprintf(pf, "first_name=%s\n", store->profile.first_name);
    fprintf(pf, "last_name=%s\n", store->profile.last_name);
    fprintf(pf, "email=%s\n", store->profile.email);
    fprintf(pf, "phone=%s\n", store->profile.phone);
    fprintf(pf, "country=%s\n", store->profile.country);
    fprintf(pf, "currency_code=%s\n", store->profile.currency_code);
    fprintf(pf, "currency_symbol=%s\n", store->profile.currency_symbol);
    fprintf(pf, "avatar_id=%d\n", store->profile.avatar_id);
    fprintf(pf, "accent_theme=%d\n", store->profile.accent_theme);
    fclose(pf);

    FILE *bf = fopen(budget_path, "w");
    if (bf == NULL) return 0;
    fprintf(bf, "monthly_budget=%.2f\n", store->budget.monthly_budget);
    fprintf(bf, "savings_goal=%.2f\n", store->budget.savings_goal);
    fprintf(bf, "allowance_set=%d\n", store->budget.allowance_set);
    fprintf(bf, "active_month=%s\n", store->budget.active_month);
    fprintf(bf, "current_day=%d\n", store->budget.current_day);
    fprintf(bf, "alert_threshold_pct=%.2f\n", store->budget.alert_threshold_pct);
    fprintf(bf, "next_id=%d\n", store->next_id);
    fclose(bf);

    FILE *ef = fopen(expenses_path, "w");
    if (ef == NULL) return 0;
    fprintf(ef, "# SpendWise Expenses v%s\n", SPENDWISE_VERSION);
    fprintf(ef, "# id|date|category|amount|description\n");
    for (int i = 0; i < store->count; i++) {
        const Expense *e = &store->items[i];
        fprintf(ef, "%d|%s|%s|%.2f|%s\n",
                e->id, e->date, e->category, e->amount, e->description);
    }
    fclose(ef);
    return 1;
}

int sw_load_store(ExpenseStore *store, const char *expenses_path,
                  const char *budget_path, const char *profile_path) {
    if (store == NULL || expenses_path == NULL || budget_path == NULL || profile_path == NULL) {
        return 0;
    }

    sw_init_store(store);

    FILE *pf = fopen(profile_path, "r");
    FILE *bf = fopen(budget_path, "r");
    FILE *ef = fopen(expenses_path, "r");
    if (pf == NULL && bf == NULL && ef == NULL) {
        return 0;
    }

    if (pf != NULL) {
        char line[160];
        while (fgets(line, sizeof(line), pf) != NULL) {
            strip_eol(line);
            int ival = 0;
            if (sscanf(line, "is_configured=%d", &ival) == 1) {
                store->profile.is_configured = (ival != 0);
            } else if (strncmp(line, "first_name=", 11) == 0) {
                copy_bounded(store->profile.first_name, sizeof(store->profile.first_name), line + 11);
            } else if (strncmp(line, "last_name=", 10) == 0) {
                copy_bounded(store->profile.last_name, sizeof(store->profile.last_name), line + 10);
            } else if (strncmp(line, "email=", 6) == 0) {
                copy_bounded(store->profile.email, sizeof(store->profile.email), line + 6);
            } else if (strncmp(line, "phone=", 6) == 0) {
                copy_bounded(store->profile.phone, sizeof(store->profile.phone), line + 6);
            } else if (strncmp(line, "country=", 8) == 0) {
                copy_bounded(store->profile.country, sizeof(store->profile.country), line + 8);
            } else if (strncmp(line, "currency_code=", 14) == 0) {
                copy_bounded(store->profile.currency_code, sizeof(store->profile.currency_code), line + 14);
            } else if (strncmp(line, "currency_symbol=", 16) == 0) {
                copy_bounded(store->profile.currency_symbol, sizeof(store->profile.currency_symbol), line + 16);
            } else if (sscanf(line, "avatar_id=%d", &ival) == 1 && ival >= 0 && ival < MAX_AVATARS) {
                store->profile.avatar_id = ival;
            } else if (sscanf(line, "accent_theme=%d", &ival) == 1 && ival >= 0 && ival < MAX_THEMES) {
                store->profile.accent_theme = ival;
            }
        }
        fclose(pf);
    }

    if (bf != NULL) {
        char line[128];
        while (fgets(line, sizeof(line), bf) != NULL) {
            float fval = 0.0f;
            int ival = 0;
            char sval[32] = {0};
            if (sscanf(line, "monthly_budget=%f", &fval) == 1 && fval >= 0.0f) {
                store->budget.monthly_budget = fval;
            } else if (sscanf(line, "savings_goal=%f", &fval) == 1 && fval >= 0.0f) {
                store->budget.savings_goal = fval;
            } else if (sscanf(line, "allowance_set=%d", &ival) == 1) {
                store->budget.allowance_set = (ival != 0);
            } else if (sscanf(line, "active_month=%7s", sval) == 1 && sw_is_valid_month(sval)) {
                copy_bounded(store->budget.active_month, sizeof(store->budget.active_month), sval);
            } else if (sscanf(line, "current_day=%d", &ival) == 1 && ival >= 1 && ival <= 31) {
                store->budget.current_day = ival;
            } else if (sscanf(line, "alert_threshold_pct=%f", &fval) == 1 && fval > 0.0f && fval <= 100.0f) {
                store->budget.alert_threshold_pct = fval;
            } else if (sscanf(line, "next_id=%d", &ival) == 1 && ival >= 1) {
                store->next_id = ival;
            }
        }
        fclose(bf);
    }

    int max_id_seen = 0;
    if (ef != NULL) {
        char line[256];
        while (fgets(line, sizeof(line), ef) != NULL && store->count < MAX_EXPENSES) {
            if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
            strip_eol(line);

            int id = 0;
            char date[12] = {0}, category[20] = {0}, description[50] = {0};
            float amount = 0.0f;

            if (sscanf(line, "%d|%11[^|]|%19[^|]|%f|%49[^\n]",
                       &id, date, category, &amount, description) == 5) {
                if (id > 0 && sw_is_valid_date(date) && amount > 0.0f) {
                    Expense *e = &store->items[store->count++];
                    e->id = id;
                    copy_bounded(e->date, sizeof(e->date), date);
                    copy_bounded(e->category, sizeof(e->category), category);
                    copy_bounded(e->description, sizeof(e->description), description);
                    e->amount = amount;
                    if (id > max_id_seen) max_id_seen = id;
                }
            }
        }
        fclose(ef);
    }

    if (store->next_id <= max_id_seen) store->next_id = max_id_seen + 1;
    return 1;
}

int sw_export_monthly_report(const ExpenseStore *store, const SpendingAnalytics *analytics,
                             const char *output_path) {
    if (store == NULL || analytics == NULL || output_path == NULL) return 0;
    sw_ensure_directories();

    FILE *fp = fopen(output_path, "w");
    if (fp == NULL) return 0;

    const char *sym = (store->profile.currency_symbol[0] != '\0')
                      ? store->profile.currency_symbol : "Rs.";

    char fullName[64], month_title[32];
    sw_format_full_name(&store->profile, fullName, sizeof(fullName));
    sw_format_month_title(store->budget.active_month, month_title, sizeof(month_title));

    int total_slots = 20;
    int filled = (int)((analytics->budget_used_pct / 100.0f) * total_slots + 0.5f);
    if (filled < 0) filled = 0;
    if (filled > total_slots) filled = total_slots;

    fprintf(fp, "============== SPENDWISE ==============\n");
    fprintf(fp, "     Spend Smarter, Live Lighter\n\n");
    if (store->profile.is_configured) {
        fprintf(fp, "Name       : %s\n", fullName);
        if (store->profile.email[0]) fprintf(fp, "Email      : %s\n", store->profile.email);
        if (store->profile.phone[0]) fprintf(fp, "Phone      : %s\n", store->profile.phone);
        fprintf(fp, "Country    : %s (%s)\n", store->profile.country, store->profile.currency_code);
    }
    fprintf(fp, "\n          %s SUMMARY\n\n", month_title);
    fprintf(fp, "%-20s %s %9.2f\n", "Monthly Allowance", sym, analytics->monthly_budget);
    if (analytics->savings_goal > 0.0f) {
        fprintf(fp, "%-20s %s %9.2f\n", "Savings Target", sym, analytics->savings_goal);
        fprintf(fp, "%-20s %s %9.2f\n", "Spendable Cap", sym, analytics->spendable_budget);
    }
    fprintf(fp, "%-20s %s %9.2f\n", "Total Spent", sym, analytics->total_spent);
    fprintf(fp, "%-20s %s %9.2f\n\n", "Remaining", sym, analytics->remaining_balance);
    fprintf(fp, "%-20s %8.1f%%\n\n", "Budget Used", analytics->budget_used_pct);

    fprintf(fp, "[");
    for (int i = 0; i < total_slots; i++) fputc((i < filled) ? '#' : '-', fp);
    fprintf(fp, "]\n\n");

    fprintf(fp, "------------ BY CATEGORY -------------\n\n");
    for (int i = 0; i < analytics->category_count; i++) {
        const CategorySummary *c = &analytics->categories[i];
        if (c->total > 0.0f) {
            fprintf(fp, "%-18s %s %8.2f (%5.1f%%)\n", c->category, sym, c->total, c->percentage);
        }
    }

    fprintf(fp, "\n--------------------------------------\n\n");
    fprintf(fp, "Highest Spending : %s\n", analytics->highest_category);
    if (analytics->peak_day > 0) {
        fprintf(fp, "Peak Spend Day   : Day %d (%s %.2f)\n",
                analytics->peak_day, sym, analytics->peak_day_amount);
    }
    fprintf(fp, "Active / Zero Day: %d active / %d no-spend\n",
            analytics->active_spend_days, analytics->zero_spend_days);
    fprintf(fp, "Days Remaining   : %d / %d\n", analytics->days_remaining, analytics->days_in_month);
    fprintf(fp, "Safe Daily Limit : %s %.2f / day\n", sym, analytics->safe_daily_limit);
    fprintf(fp, "Daily Avg So Far : %s %.2f / day\n", sym, analytics->avg_daily_spend);
    fprintf(fp, "Projected Spend  : %s %.2f\n", sym, analytics->projected_spend);
    fprintf(fp, "Projected Savings: %s %.2f\n", sym, analytics->projected_savings);
    fprintf(fp, "STATUS           : %s\n", sw_status_label(analytics->status));
    fprintf(fp, "ALERT            : %s\n\n", analytics->alert_message);

    Expense month_items[MAX_EXPENSES];
    int n = sw_filter_expenses(store, store->budget.active_month, "ALL", NULL,
                               month_items, MAX_EXPENSES);
    sw_sort_expenses(month_items, n, SORT_BY_DATE, SORT_ASC);

    fprintf(fp, "------------ TRANSACTIONS ------------\n");
    fprintf(fp, "%-4s %-12s %-14s %-12s %s\n", "ID", "Date", "Category", "Amount", "Description");
    for (int i = 0; i < n; i++) {
        fprintf(fp, "%-4d %-12s %-14s %s%8.2f %s\n",
                month_items[i].id, month_items[i].date, month_items[i].category,
                sym, month_items[i].amount, month_items[i].description);
    }
    fprintf(fp, "======================================\n");
    fclose(fp);
    return 1;
}

static void write_csv_escaped(FILE *fp, const char *s) {
    fputc('"', fp);
    if (s) {
        for (const char *p = s; *p != '\0'; p++) {
            if (*p == '"') fputc('"', fp);
            fputc(*p, fp);
        }
    }
    fputc('"', fp);
}

int sw_export_csv(const ExpenseStore *store, const char *month_filter,
                  const char *output_path) {
    if (store == NULL || output_path == NULL) return 0;
    sw_ensure_directories();

    FILE *fp = fopen(output_path, "w");
    if (fp == NULL) return 0;

    const char *mFilter = (month_filter && month_filter[0]) ? month_filter : "ALL";
    Expense list[MAX_EXPENSES];
    int n = sw_filter_expenses(store, mFilter, "ALL", NULL, list, MAX_EXPENSES);
    sw_sort_expenses(list, n, SORT_BY_DATE, SORT_ASC);

    fprintf(fp, "ID,Date,Category,Amount,Currency,Description\n");
    const char *cur = store->profile.currency_code[0] ? store->profile.currency_code : "INR";
    for (int i = 0; i < n; i++) {
        fprintf(fp, "%d,%s,", list[i].id, list[i].date);
        write_csv_escaped(fp, list[i].category);
        fprintf(fp, ",%.2f,", list[i].amount);
        write_csv_escaped(fp, cur);
        fputc(',', fp);
        write_csv_escaped(fp, list[i].description);
        fputc('\n', fp);
    }
    fclose(fp);
    return 1;
}
