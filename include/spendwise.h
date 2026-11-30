#ifndef SPENDWISE_H
#define SPENDWISE_H

#include <stddef.h>

#define SPENDWISE_VERSION "3.0.0"
#define MAX_EXPENSES 1000
#define MAX_CATEGORIES 7
#define MAX_COUNTRIES 12
#define MAX_CURRENCIES 12
#define MAX_AVATARS 12
#define MAX_THEMES 4

#define DATA_DIR "data"
#define EXPENSES_FILE "data/expenses.txt"
#define BUDGET_FILE "data/budget.txt"
#define PROFILE_FILE "data/profile.txt"
#define REPORTS_DIR "reports"

/* Core Expense structure (matches project specification) */
typedef struct {
    int id;
    char date[12];        /* Format: YYYY-MM-DD */
    char category[20];    /* Food, Transport, Shopping, Education, Entertainment, Subscriptions, Other */
    char description[50]; /* Short note about the expense */
    float amount;         /* Amount in user's country currency */
} Expense;

typedef struct {
    int is_configured;        /* 0 = show onboarding, 1 = profile ready */
    char first_name[24];      /* Required */
    char last_name[24];       /* Required or optional */
    char email[64];           /* Optional */
    char phone[24];           /* Optional */
    char country[32];         /* Selected country (auto-selects currency) */
    char currency_code[8];    /* e.g. INR, USD, EUR, GBP */
    char currency_symbol[8];  /* e.g. Rs., $, EUR, GBP */
    int avatar_id;            /* 0..11 minimalist vector avatar index */
    int accent_theme;         /* 0=Sapphire, 1=Emerald, 2=Violet, 3=Graphite */
} UserProfile;

typedef struct {
    const char *country;
    const char *currency_code;
    const char *currency_symbol;
} CountryPreset;

typedef struct {
    const char *code;
    const char *symbol;
    const char *label;
} CurrencyPreset;

typedef struct {
    float monthly_budget;     /* 0.0f until user adds allowance for the month */
    float savings_goal;       /* Optional monthly savings reserve (protected before daily division) */
    int allowance_set;        /* 0 = not yet added for active_month, 1 = added */
    char active_month[8];     /* Format: YYYY-MM (auto-fetched from system date) */
    int current_day;          /* 1..days_in_month (auto-fetched from system date) */
    float alert_threshold_pct;/* Default: 80.0% */
} BudgetConfig;

typedef enum {
    STATUS_ON_TRACK = 0,
    STATUS_CAUTION = 1,
    STATUS_OVERSPENDING = 2
} BudgetStatus;

typedef struct {
    char category[20];
    float total;
    int count;
    float percentage;
} CategorySummary;

typedef struct {
    float monthly_budget;
    float savings_goal;
    float spendable_budget;
    int allowance_set;
    float total_spent;
    float remaining_balance;
    float spendable_remaining;
    float budget_used_pct;
    int days_in_month;
    int current_day;
    int days_remaining;
    float safe_daily_limit;
    float avg_daily_spend;
    float projected_spend;
    float projected_savings;
    float daily_totals[31];
    int peak_day;
    float peak_day_amount;
    int active_spend_days;
    int zero_spend_days;
    int transaction_count;
    char highest_category[20];
    float highest_category_amount;
    CategorySummary categories[MAX_CATEGORIES];
    int category_count;
    BudgetStatus status;
    char alert_message[160];
} SpendingAnalytics;

typedef enum {
    SORT_BY_DATE = 0,
    SORT_BY_AMOUNT = 1,
    SORT_BY_CATEGORY = 2,
    SORT_BY_ID = 3
} SortField;

typedef enum {
    SORT_DESC = 0,
    SORT_ASC = 1
} SortOrder;

typedef struct {
    Expense items[MAX_EXPENSES];
    int count;
    int next_id;
    BudgetConfig budget;
    UserProfile profile;
} ExpenseStore;

/* Reference Tables */
extern const char *SPENDWISE_CATEGORIES[MAX_CATEGORIES];
extern const CountryPreset SPENDWISE_COUNTRIES[MAX_COUNTRIES];
extern const CurrencyPreset SPENDWISE_CURRENCIES[MAX_CURRENCIES];
extern const char *SPENDWISE_AVATARS[MAX_AVATARS];
extern const char *SPENDWISE_THEMES[MAX_THEMES];

/* Initialization & Date Utilities */
void sw_init_store(ExpenseStore *store);
void sw_init_default_profile(UserProfile *profile);
void sw_get_today_date(char *out_date, size_t size);
void sw_get_current_month(char *out_month, size_t size);
int sw_get_current_day_of_month(void);
int sw_days_in_month(int year, int month);
int sw_days_in_month_str(const char *yyyy_mm);
int sw_is_valid_date(const char *date);
int sw_is_valid_month(const char *month);
int sw_is_valid_category(const char *category);
void sw_format_month_title(const char *yyyy_mm, char *out_title, size_t size);
int sw_find_country_index(const char *country);
int sw_find_currency_by_country(const char *country);
int sw_find_currency_index(const char *code, const char *symbol);

/* Profile & Allowance Management */
int sw_set_profile(ExpenseStore *store, const char *first_name, const char *last_name,
                   const char *email, const char *phone, const char *country,
                   int avatar_id, int accent_theme);
void sw_format_full_name(const UserProfile *profile, char *out, size_t size);
int sw_set_monthly_allowance(ExpenseStore *store, float amount);
int sw_set_monthly_allowance_with_goal(ExpenseStore *store, float amount, float savings_goal);

/* CRUD Operations */
int sw_add_expense(ExpenseStore *store, const char *date, const char *category,
                   const char *description, float amount, int *out_id);
int sw_edit_expense(ExpenseStore *store, int id, const char *date, const char *category,
                    const char *description, float amount);
int sw_delete_expense(ExpenseStore *store, int id);
Expense *sw_find_expense_by_id(ExpenseStore *store, int id);

/* Searching & Sorting */
int sw_filter_expenses(const ExpenseStore *store, const char *month_filter,
                       const char *category_filter, const char *query,
                       Expense *out_list, int max_out);
void sw_sort_expenses(Expense *list, int count, SortField field, SortOrder order);

/* Optional Sample Data & Clear Data */
void sw_load_sample_data(ExpenseStore *store);
void sw_clear_all_data(ExpenseStore *store);

/* Analytics & Safe Daily Spending Limit */
void sw_compute_analytics(const ExpenseStore *store, const char *month_filter,
                          SpendingAnalytics *out);
const char *sw_status_label(BudgetStatus status);

/* Storage & Report Export (File Handling) */
int sw_ensure_directories(void);
int sw_save_store(const ExpenseStore *store, const char *expenses_path,
                  const char *budget_path, const char *profile_path);
int sw_load_store(ExpenseStore *store, const char *expenses_path,
                  const char *budget_path, const char *profile_path);
int sw_export_monthly_report(const ExpenseStore *store, const SpendingAnalytics *analytics,
                             const char *output_path);
int sw_export_csv(const ExpenseStore *store, const char *month_filter,
                  const char *output_path);

#endif /* SPENDWISE_H */
