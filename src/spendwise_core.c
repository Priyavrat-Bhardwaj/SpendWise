#include "spendwise.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

const char *SPENDWISE_CATEGORIES[MAX_CATEGORIES] = {
    "Food",
    "Transport",
    "Shopping",
    "Education",
    "Entertainment",
    "Subscriptions",
    "Other"
};

const CountryPreset SPENDWISE_COUNTRIES[MAX_COUNTRIES] = {
    { "India",          "INR", "Rs." },
    { "United States",  "USD", "$"   },
    { "United Kingdom", "GBP", "\xC2\xA3" },
    { "European Union", "EUR", "\xE2\x82\xAC" },
    { "Canada",         "CAD", "C$"  },
    { "Australia",      "AUD", "A$"  },
    { "Singapore",      "SGD", "S$"  },
    { "UAE",            "AED", "AED" },
    { "Japan",          "JPY", "\xC2\xA5" },
    { "Pakistan",       "PKR", "Rs." },
    { "Bangladesh",     "BDT", "\xE0\xA7\xB3" },
    { "Other",          "USD", "$"   }
};

const CurrencyPreset SPENDWISE_CURRENCIES[MAX_CURRENCIES] = {
    { "INR", "Rs.",          "INR (Rs.) - Indian Rupee"      },
    { "INR", "\xE2\x82\xB9", "INR (\xE2\x82\xB9) - Indian Rupee" },
    { "USD", "$",            "USD ($) - US Dollar"           },
    { "EUR", "\xE2\x82\xAC", "EUR (\xE2\x82\xAC) - Euro"     },
    { "GBP", "\xC2\xA3",     "GBP (\xC2\xA3) - British Pound" },
    { "CAD", "C$",           "CAD (C$) - Canadian Dollar"    },
    { "AUD", "A$",           "AUD (A$) - Australian Dollar"  },
    { "SGD", "S$",           "SGD (S$) - Singapore Dollar"   },
    { "AED", "AED",          "AED - UAE Dirham"              },
    { "JPY", "\xC2\xA5",     "JPY (\xC2\xA5) - Japanese Yen" },
    { "PKR", "Rs.",          "PKR (Rs.) - Pakistani Rupee"   },
    { "BDT", "\xE0\xA7\xB3", "BDT (\xE0\xA7\xB3) - Bangladeshi Taka" }
};

const char *SPENDWISE_AVATARS[MAX_AVATARS] = {
    "Initials",
    "Portrait",
    "Horizon",
    "Prism",
    "Card",
    "Sprout",
    "Meridian",
    "Spark",
    "Crescent",
    "Summit",
    "Loop",
    "Facet"
};

const char *SPENDWISE_THEMES[MAX_THEMES] = {
    "Sapphire",
    "Emerald",
    "Violet",
    "Graphite"
};

static void safe_copy(char *dst, size_t dst_size, const char *src) {
    if (dst == NULL || dst_size == 0) return;
    if (src == NULL) { dst[0] = '\0'; return; }
    size_t i = 0;
    while (i + 1 < dst_size && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void sanitize_text(char *text) {
    if (text == NULL) return;
    for (size_t i = 0; text[i] != '\0'; i++) {
        if (text[i] == '|' || text[i] == '\r' || text[i] == '\n') {
            text[i] = ' ';
        }
    }
}

static int str_contains_icase(const char *haystack, const char *needle) {
    if (needle == NULL || needle[0] == '\0') return 1;
    if (haystack == NULL) return 0;
    size_t h_len = strlen(haystack);
    size_t n_len = strlen(needle);
    if (n_len > h_len) return 0;
    for (size_t i = 0; i <= h_len - n_len; i++) {
        size_t j = 0;
        while (j < n_len &&
               tolower((unsigned char)haystack[i + j]) == tolower((unsigned char)needle[j])) {
            j++;
        }
        if (j == n_len) return 1;
    }
    return 0;
}

static int str_equals_icase(const char *a, const char *b) {
    if (a == NULL || b == NULL) return 0;
    while (*a && *b) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return 0;
        a++;
        b++;
    }
    return (*a == '\0' && *b == '\0');
}

void sw_get_today_date(char *out_date, size_t size) {
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt != NULL) {
        snprintf(out_date, size, "%04d-%02d-%02d",
                 lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday);
    } else {
        safe_copy(out_date, size, "2026-11-15");
    }
}

void sw_get_current_month(char *out_month, size_t size) {
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt != NULL) {
        snprintf(out_month, size, "%04d-%02d",
                 lt->tm_year + 1900, lt->tm_mon + 1);
    } else {
        safe_copy(out_month, size, "2026-11");
    }
}

int sw_get_current_day_of_month(void) {
    time_t now = time(NULL);
    struct tm *lt = localtime(&now);
    if (lt != NULL) {
        return lt->tm_mday;
    }
    return 15;
}

int sw_days_in_month(int year, int month) {
    switch (month) {
        case 1: case 3: case 5: case 7: case 8: case 10: case 12:
            return 31;
        case 4: case 6: case 9: case 11:
            return 30;
        case 2: {
            int is_leap = ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0));
            return is_leap ? 29 : 28;
        }
        default:
            return 30;
    }
}

int sw_days_in_month_str(const char *yyyy_mm) {
    int y = 2026, m = 11;
    if (yyyy_mm != NULL && sscanf(yyyy_mm, "%d-%d", &y, &m) == 2) {
        return sw_days_in_month(y, m);
    }
    return 30;
}

int sw_is_valid_month(const char *month) {
    if (month == NULL || strlen(month) != 7 || month[4] != '-') return 0;
    for (int i = 0; i < 7; i++) {
        if (i == 4) continue;
        if (!isdigit((unsigned char)month[i])) return 0;
    }
    int y = 0, m = 0;
    if (sscanf(month, "%d-%d", &y, &m) != 2) return 0;
    return (y >= 2000 && y <= 2100 && m >= 1 && m <= 12);
}

int sw_is_valid_date(const char *date) {
    if (date == NULL || strlen(date) != 10) return 0;
    if (date[4] != '-' || date[7] != '-') return 0;
    for (int i = 0; i < 10; i++) {
        if (i == 4 || i == 7) continue;
        if (!isdigit((unsigned char)date[i])) return 0;
    }
    int y = 0, m = 0, d = 0;
    if (sscanf(date, "%d-%d-%d", &y, &m, &d) != 3) return 0;
    if (y < 2000 || y > 2100 || m < 1 || m > 12) return 0;
    int max_d = sw_days_in_month(y, m);
    return (d >= 1 && d <= max_d);
}

int sw_is_valid_category(const char *category) {
    if (category == NULL || category[0] == '\0') return 0;
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        if (str_equals_icase(category, SPENDWISE_CATEGORIES[i])) return 1;
    }
    return 0;
}

static void normalize_category(const char *input, char *out, size_t out_size) {
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        if (str_equals_icase(input, SPENDWISE_CATEGORIES[i])) {
            safe_copy(out, out_size, SPENDWISE_CATEGORIES[i]);
            return;
        }
    }
    safe_copy(out, out_size, "Other");
}

void sw_format_month_title(const char *yyyy_mm, char *out_title, size_t size) {
    static const char *MONTH_NAMES[12] = {
        "JANUARY", "FEBRUARY", "MARCH", "APRIL", "MAY", "JUNE",
        "JULY", "AUGUST", "SEPTEMBER", "OCTOBER", "NOVEMBER", "DECEMBER"
    };
    int y = 2026, m = 11;
    if (yyyy_mm != NULL && sscanf(yyyy_mm, "%d-%d", &y, &m) == 2 && m >= 1 && m <= 12) {
        snprintf(out_title, size, "%s %d", MONTH_NAMES[m - 1], y);
    } else {
        safe_copy(out_title, size, "MONTHLY");
    }
}

int sw_find_country_index(const char *country) {
    if (country == NULL) return 0;
    for (int i = 0; i < MAX_COUNTRIES; i++) {
        if (str_equals_icase(country, SPENDWISE_COUNTRIES[i].country)) return i;
    }
    return 0;
}

int sw_find_currency_by_country(const char *country) {
    int idx = sw_find_country_index(country);
    return sw_find_currency_index(SPENDWISE_COUNTRIES[idx].currency_code,
                                  SPENDWISE_COUNTRIES[idx].currency_symbol);
}

int sw_find_currency_index(const char *code, const char *symbol) {
    if (code == NULL) return 0;
    for (int i = 0; i < MAX_CURRENCIES; i++) {
        if (str_equals_icase(code, SPENDWISE_CURRENCIES[i].code)) {
            if (symbol == NULL || symbol[0] == '\0' ||
                strcmp(symbol, SPENDWISE_CURRENCIES[i].symbol) == 0) {
                return i;
            }
        }
    }
    for (int i = 0; i < MAX_CURRENCIES; i++) {
        if (str_equals_icase(code, SPENDWISE_CURRENCIES[i].code)) return i;
    }
    return 0;
}

void sw_init_default_profile(UserProfile *profile) {
    if (profile == NULL) return;
    memset(profile, 0, sizeof(UserProfile));
    profile->is_configured = 0;
    safe_copy(profile->country, sizeof(profile->country), "India");
    safe_copy(profile->currency_code, sizeof(profile->currency_code), "INR");
    safe_copy(profile->currency_symbol, sizeof(profile->currency_symbol), "Rs.");
    profile->avatar_id = 0;
    profile->accent_theme = 0;
}

void sw_init_store(ExpenseStore *store) {
    if (store == NULL) return;
    memset(store, 0, sizeof(ExpenseStore));
    store->count = 0;
    store->next_id = 1;
    store->budget.monthly_budget = 0.0f;
    store->budget.savings_goal = 0.0f;
    store->budget.allowance_set = 0;
    sw_get_current_month(store->budget.active_month, sizeof(store->budget.active_month));
    store->budget.current_day = sw_get_current_day_of_month();
    store->budget.alert_threshold_pct = 80.0f;
    sw_init_default_profile(&store->profile);
}

int sw_set_profile(ExpenseStore *store, const char *first_name, const char *last_name,
                   const char *email, const char *phone, const char *country,
                   int avatar_id, int accent_theme) {
    if (store == NULL || first_name == NULL || first_name[0] == '\0') {
        return 0;
    }

    UserProfile *p = &store->profile;
    p->is_configured = 1;
    safe_copy(p->first_name, sizeof(p->first_name), first_name);
    sanitize_text(p->first_name);

    safe_copy(p->last_name, sizeof(p->last_name), last_name ? last_name : "");
    sanitize_text(p->last_name);

    safe_copy(p->email, sizeof(p->email), email ? email : "");
    sanitize_text(p->email);

    safe_copy(p->phone, sizeof(p->phone), phone ? phone : "");
    sanitize_text(p->phone);

    int cIdx = sw_find_country_index(country);
    safe_copy(p->country, sizeof(p->country), SPENDWISE_COUNTRIES[cIdx].country);
    safe_copy(p->currency_code, sizeof(p->currency_code), SPENDWISE_COUNTRIES[cIdx].currency_code);
    safe_copy(p->currency_symbol, sizeof(p->currency_symbol), SPENDWISE_COUNTRIES[cIdx].currency_symbol);

    p->avatar_id = (avatar_id >= 0 && avatar_id < MAX_AVATARS) ? avatar_id : 0;
    p->accent_theme = (accent_theme >= 0 && accent_theme < MAX_THEMES) ? accent_theme : 0;
    return 1;
}

void sw_format_full_name(const UserProfile *profile, char *out, size_t size) {
    if (!out || size == 0) return;
    if (!profile || profile->first_name[0] == '\0') {
        safe_copy(out, size, "Student");
        return;
    }
    if (profile->last_name[0] != '\0') {
        snprintf(out, size, "%s %s", profile->first_name, profile->last_name);
    } else {
        safe_copy(out, size, profile->first_name);
    }
}

int sw_set_monthly_allowance(ExpenseStore *store, float amount) {
    if (store == NULL) return 0;
    return sw_set_monthly_allowance_with_goal(store, amount, store->budget.savings_goal);
}

int sw_set_monthly_allowance_with_goal(ExpenseStore *store, float amount, float savings_goal) {
    if (store == NULL || amount <= 0.0f) return 0;
    if (savings_goal < 0.0f) savings_goal = 0.0f;
    if (savings_goal > amount) savings_goal = amount;
    store->budget.monthly_budget = amount;
    store->budget.savings_goal = savings_goal;
    store->budget.allowance_set = 1;
    return 1;
}

int sw_add_expense(ExpenseStore *store, const char *date, const char *category,
                   const char *description, float amount, int *out_id) {
    if (store == NULL || store->count >= MAX_EXPENSES) return 0;
    if (!sw_is_valid_date(date) || amount <= 0.0f) return 0;

    Expense *e = &store->items[store->count];
    e->id = store->next_id++;
    safe_copy(e->date, sizeof(e->date), date);
    normalize_category(category, e->category, sizeof(e->category));
    safe_copy(e->description, sizeof(e->description),
              (description && description[0] != '\0') ? description : "General expense");
    sanitize_text(e->description);
    e->amount = amount;

    store->count++;
    if (out_id != NULL) *out_id = e->id;
    return 1;
}

Expense *sw_find_expense_by_id(ExpenseStore *store, int id) {
    if (store == NULL) return NULL;
    for (int i = 0; i < store->count; i++) {
        if (store->items[i].id == id) return &store->items[i];
    }
    return NULL;
}

int sw_edit_expense(ExpenseStore *store, int id, const char *date, const char *category,
                    const char *description, float amount) {
    Expense *e = sw_find_expense_by_id(store, id);
    if (e == NULL || !sw_is_valid_date(date) || amount <= 0.0f) return 0;
    safe_copy(e->date, sizeof(e->date), date);
    normalize_category(category, e->category, sizeof(e->category));
    safe_copy(e->description, sizeof(e->description),
              (description && description[0] != '\0') ? description : "General expense");
    sanitize_text(e->description);
    e->amount = amount;
    return 1;
}

int sw_delete_expense(ExpenseStore *store, int id) {
    if (store == NULL) return 0;
    int found_index = -1;
    for (int i = 0; i < store->count; i++) {
        if (store->items[i].id == id) { found_index = i; break; }
    }
    if (found_index < 0) return 0;
    for (int i = found_index; i < store->count - 1; i++) {
        store->items[i] = store->items[i + 1];
    }
    store->count--;
    return 1;
}

int sw_filter_expenses(const ExpenseStore *store, const char *month_filter,
                       const char *category_filter, const char *query,
                       Expense *out_list, int max_out) {
    if (store == NULL || out_list == NULL || max_out <= 0) return 0;
    int matched = 0;
    int filter_month = (month_filter != NULL && month_filter[0] != '\0' &&
                        !str_equals_icase(month_filter, "ALL"));
    int filter_cat = (category_filter != NULL && category_filter[0] != '\0' &&
                      !str_equals_icase(category_filter, "ALL") &&
                      !str_equals_icase(category_filter, "All Categories"));

    for (int i = 0; i < store->count && matched < max_out; i++) {
        const Expense *e = &store->items[i];
        if (filter_month && strncmp(e->date, month_filter, 7) != 0) continue;
        if (filter_cat && !str_equals_icase(e->category, category_filter)) continue;
        if (query != NULL && query[0] != '\0') {
            int hit = str_contains_icase(e->description, query) ||
                      str_contains_icase(e->category, query) ||
                      str_contains_icase(e->date, query);
            if (!hit) continue;
        }
        out_list[matched++] = *e;
    }
    return matched;
}

static int compare_expenses(const Expense *a, const Expense *b, SortField field, SortOrder order) {
    int cmp = 0;
    switch (field) {
        case SORT_BY_AMOUNT:
            if (a->amount < b->amount) cmp = -1;
            else if (a->amount > b->amount) cmp = 1;
            else cmp = (a->id < b->id) ? -1 : (a->id > b->id ? 1 : 0);
            break;
        case SORT_BY_CATEGORY:
            cmp = strcmp(a->category, b->category);
            if (cmp == 0) cmp = strcmp(a->date, b->date);
            break;
        case SORT_BY_ID:
            cmp = (a->id < b->id) ? -1 : (a->id > b->id ? 1 : 0);
            break;
        case SORT_BY_DATE:
        default:
            cmp = strcmp(a->date, b->date);
            if (cmp == 0) cmp = (a->id < b->id) ? -1 : (a->id > b->id ? 1 : 0);
            break;
    }
    return (order == SORT_DESC) ? -cmp : cmp;
}

void sw_sort_expenses(Expense *list, int count, SortField field, SortOrder order) {
    if (list == NULL || count <= 1) return;
    for (int i = 0; i < count - 1; i++) {
        int best_idx = i;
        for (int j = i + 1; j < count; j++) {
            if (compare_expenses(&list[j], &list[best_idx], field, order) < 0) {
                best_idx = j;
            }
        }
        if (best_idx != i) {
            Expense temp = list[i];
            list[i] = list[best_idx];
            list[best_idx] = temp;
        }
    }
}

void sw_clear_all_data(ExpenseStore *store) {
    sw_init_store(store);
}

void sw_load_sample_data(ExpenseStore *store) {
    if (store == NULL) return;
    char active_month[8];
    sw_get_current_month(active_month, sizeof(active_month));

    store->count = 0;
    store->next_id = 1;
    store->budget.monthly_budget = 12000.0f;
    store->budget.allowance_set = 1;
    safe_copy(store->budget.active_month, sizeof(store->budget.active_month), active_month);
    int dim = sw_days_in_month_str(active_month);
    store->budget.current_day = (dim >= 16) ? (dim - 14) : (dim / 2 + 1);
    store->budget.alert_threshold_pct = 80.0f;

    if (!store->profile.is_configured) {
        sw_set_profile(store, "Alex", "Mercer", "alex@example.com", "", "India", 0, 0);
    }

    typedef struct {
        int day;
        const char *category;
        const char *desc;
        float amount;
    } SampleEntry;

    const SampleEntry samples[] = {
        { 1, "Food",          "Campus canteen lunch & chai",       450.0f },
        { 2, "Transport",     "Monthly metro student pass",        850.0f },
        { 3, "Education",     "C programming textbook & notes",    620.0f },
        { 4, "Food",          "Hostel mess snacks & coffee",       550.0f },
        { 5, "Entertainment", "Weekend cinema with friends",       650.0f },
        { 6, "Shopping",      "College hoodie & backpack strap",  1100.0f },
        { 8, "Food",          "Biryani & hostel dinner treat",     820.0f },
        { 9, "Education",     "Lab manual printing & stationery",  180.0f },
        {10, "Transport",     "Auto rickshaw to seminar",          350.0f },
        {11, "Entertainment", "Gaming cafe & music streaming",     550.0f },
        {12, "Shopping",      "USB flash drive & phone cable",     400.0f },
        {14, "Food",          "Groceries, fruit & hostel pantry",  980.0f }
    };

    int n = (int)(sizeof(samples) / sizeof(samples[0]));
    for (int i = 0; i < n; i++) {
        char date_buf[24];
        int d = samples[i].day;
        if (d < 1) d = 1;
        if (d > dim) d = dim;
        snprintf(date_buf, sizeof(date_buf), "%s-%02d", active_month, d);
        sw_add_expense(store, date_buf, samples[i].category, samples[i].desc, samples[i].amount, NULL);
    }
}
