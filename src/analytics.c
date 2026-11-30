#include "spendwise.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *sw_status_label(BudgetStatus status) {
    switch (status) {
        case STATUS_ON_TRACK:     return "ON TRACK";
        case STATUS_CAUTION:      return "CAUTION";
        case STATUS_OVERSPENDING: return "OVERSPENDING";
        default:                  return "UNKNOWN";
    }
}

void sw_compute_analytics(const ExpenseStore *store, const char *month_filter,
                          SpendingAnalytics *out) {
    if (store == NULL || out == NULL) {
        return;
    }

    memset(out, 0, sizeof(SpendingAnalytics));

    const char *sym = (store->profile.currency_symbol[0] != '\0')
                      ? store->profile.currency_symbol
                      : "Rs.";

    const char *target_month = (month_filter != NULL && month_filter[0] != '\0')
                               ? month_filter
                               : store->budget.active_month;

    out->allowance_set  = (store->budget.allowance_set && store->budget.monthly_budget > 0.0f);
    out->monthly_budget = out->allowance_set ? store->budget.monthly_budget : 0.0f;
    out->savings_goal   = (out->allowance_set && store->budget.savings_goal > 0.0f)
                          ? store->budget.savings_goal : 0.0f;
    if (out->savings_goal > out->monthly_budget) out->savings_goal = out->monthly_budget;
    out->spendable_budget = out->monthly_budget - out->savings_goal;

    out->days_in_month = sw_days_in_month_str(target_month);
    out->current_day = store->budget.current_day;
    if (out->current_day < 1) out->current_day = 1;
    if (out->current_day > out->days_in_month) out->current_day = out->days_in_month;

    /* Remaining days from current_day through end of month (inclusive of today) */
    out->days_remaining = out->days_in_month - out->current_day + 1;
    if (out->days_remaining < 1) out->days_remaining = 1;

    /* Initialize category buckets */
    out->category_count = MAX_CATEGORIES;
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        snprintf(out->categories[i].category, sizeof(out->categories[i].category),
                 "%s", SPENDWISE_CATEGORIES[i]);
        out->categories[i].total = 0.0f;
        out->categories[i].count = 0;
        out->categories[i].percentage = 0.0f;
    }

    /* Aggregate expenses for target_month */
    for (int i = 0; i < store->count; i++) {
        const Expense *e = &store->items[i];
        if (strncmp(e->date, target_month, 7) != 0) continue;
        out->total_spent += e->amount;
        out->transaction_count++;

        int day = atoi(e->date + 8);
        if (day >= 1 && day <= out->days_in_month && day <= 31) {
            out->daily_totals[day - 1] += e->amount;
        }

        int cat_idx = MAX_CATEGORIES - 1;
        for (int c = 0; c < MAX_CATEGORIES; c++) {
            if (_stricmp(e->category, out->categories[c].category) == 0) {
                cat_idx = c;
                break;
            }
        }
        out->categories[cat_idx].total += e->amount;
        out->categories[cat_idx].count++;
    }

    for (int d = 1; d <= out->days_in_month && d <= 31; d++) {
        float dt = out->daily_totals[d - 1];
        if (dt > 0.0f) {
            out->active_spend_days++;
            if (dt > out->peak_day_amount) {
                out->peak_day_amount = dt;
                out->peak_day = d;
            }
        } else if (d <= out->current_day) {
            out->zero_spend_days++;
        }
    }

    out->remaining_balance = out->monthly_budget - out->total_spent;
    out->spendable_remaining = out->spendable_budget - out->total_spent;
    float pct_denom = (out->spendable_budget > 0.0f) ? out->spendable_budget : out->monthly_budget;
    out->budget_used_pct = (pct_denom > 0.0f)
                           ? (out->total_spent / pct_denom) * 100.0f
                           : 0.0f;

    /* Safe Daily Spending Limit divided across all remaining days in the month */
    if (out->allowance_set && out->spendable_remaining > 0.0f) {
        out->safe_daily_limit = out->spendable_remaining / (float)out->days_remaining;
    } else {
        out->safe_daily_limit = 0.0f;
    }

    out->avg_daily_spend = out->total_spent / (float)out->current_day;
    out->projected_spend = out->avg_daily_spend * (float)out->days_in_month;
    out->projected_savings = out->monthly_budget - out->projected_spend;

    for (int i = 0; i < out->category_count; i++) {
        if (out->total_spent > 0.0f) {
            out->categories[i].percentage =
                (out->categories[i].total / out->total_spent) * 100.0f;
        }
    }

    for (int i = 0; i < out->category_count - 1; i++) {
        int max_idx = i;
        for (int j = i + 1; j < out->category_count; j++) {
            if (out->categories[j].total > out->categories[max_idx].total) {
                max_idx = j;
            }
        }
        if (max_idx != i) {
            CategorySummary tmp = out->categories[i];
            out->categories[i] = out->categories[max_idx];
            out->categories[max_idx] = tmp;
        }
    }

    if (out->categories[0].total > 0.0f) {
        snprintf(out->highest_category, sizeof(out->highest_category),
                 "%s", out->categories[0].category);
        out->highest_category_amount = out->categories[0].total;
    } else {
        snprintf(out->highest_category, sizeof(out->highest_category), "None");
        out->highest_category_amount = 0.0f;
    }

    if (!out->allowance_set) {
        out->status = STATUS_ON_TRACK;
        snprintf(out->alert_message, sizeof(out->alert_message),
                 "Add your allowance for this month to calculate your %d-day safe daily limit.",
                 out->days_remaining);
        return;
    }

    float threshold = store->budget.alert_threshold_pct;
    if (threshold <= 0.0f || threshold > 100.0f) threshold = 80.0f;
    float base_budget = (out->spendable_budget > 0.0f) ? out->spendable_budget : out->monthly_budget;
    float baseline_daily = base_budget / (float)out->days_in_month;

    if (out->remaining_balance <= 0.0f) {
        out->status = STATUS_OVERSPENDING;
        snprintf(out->alert_message, sizeof(out->alert_message),
                 "Allowance exhausted! Overspent by %s %.0f.",
                 sym, (out->total_spent - out->monthly_budget));
    } else if (out->savings_goal > 0.0f && out->spendable_remaining <= 0.0f) {
        out->status = STATUS_OVERSPENDING;
        snprintf(out->alert_message, sizeof(out->alert_message),
                 "Spending dipped into your %s %.0f savings reserve!",
                 sym, out->savings_goal);
    } else if (out->budget_used_pct >= threshold ||
               (out->transaction_count > 0 && out->safe_daily_limit < baseline_daily * 0.50f)) {
        out->status = STATUS_CAUTION;
        snprintf(out->alert_message, sizeof(out->alert_message),
                 "Caution: %.1f%% used. Stay under %s %.0f/day for %d days left.",
                 out->budget_used_pct, sym, out->safe_daily_limit, out->days_remaining);
    } else if (out->transaction_count == 0) {
        out->status = STATUS_ON_TRACK;
        snprintf(out->alert_message, sizeof(out->alert_message),
                 "Allowance active! You have %s %.0f/day across %d remaining days.",
                 sym, out->safe_daily_limit, out->days_remaining);
    } else {
        out->status = STATUS_ON_TRACK;
        snprintf(out->alert_message, sizeof(out->alert_message),
                 "On track! Safe to spend %s %.0f/day for the remaining %d days.",
                 sym, out->safe_daily_limit, out->days_remaining);
    }
}
