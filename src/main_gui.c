#include "spendwise_ui.h"

#include <dwmapi.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef DWMWA_USE_IMMERSIVE_DARK_MODE
#define DWMWA_USE_IMMERSIVE_DARK_MODE 20
#endif

typedef enum {
    PAGE_OVERVIEW = 0,
    PAGE_TRANSACTIONS = 1,
    PAGE_ANALYTICS = 2,
    PAGE_SETTINGS = 3
} AppPage;

typedef enum {
    MODAL_NONE = 0,
    MODAL_EXPENSE = 1,
    MODAL_ALLOWANCE = 2,
    MODAL_REPORT = 3
} ModalMode;

static const wchar_t *W_NAV_LABELS[4] = {
    L"Overview", L"Transactions", L"Analytics", L"Profile & Budget"
};

static const wchar_t *W_THEME_NAMES[MAX_THEMES] = {
    L"Sapphire", L"Emerald", L"Violet", L"Graphite"
};

static const wchar_t *W_SORT_OPTIONS[5] = {
    L"Date: Newest", L"Date: Oldest", L"Amount: High-Low", L"Amount: Low-High", L"Category: A-Z"
};

static const wchar_t *W_MONTH_OPTIONS[2] = {
    L"Active Month", L"All Months"
};

typedef struct {
    HWND hwnd;
    D2DContext d2d;
    ExpenseStore store;
    SpendingAnalytics analytics;
    Expense visibleItems[MAX_EXPENSES];
    int visibleCount;

    const wchar_t *wCountries[MAX_COUNTRIES];
    const wchar_t *wCatFilters[MAX_CATEGORIES + 1];
    wchar_t wCountryBuf[MAX_COUNTRIES][40];
    wchar_t wCatFilterBuf[MAX_CATEGORIES + 1][28];

    AppPage page;
    ModalMode modal;
    ULONGLONG startMs;
    ULONGLONG nowMs;
    FLOAT timeSec;
    FLOAT pageAnim;
    FLOAT chartAnim;
    FLOAT navAnimY;
    FLOAT modalAnim;
    FLOAT animBudget, animSpent, animRem, animSafe;

    FLOAT mouseX, mouseY;
    int mouseDown;
    int hoverNav;
    int hoverSlice;
    int hoverTxRow;
    int hoverTxAction;
    FLOAT txScrollY;
    FLOAT txTargetScrollY;

    /* Onboarding Widgets (First/Last Name, Optional Email/Phone, Country, 12 Avatars) */
    int obAvatar;
    int obTheme;
    D2D1_RECT_F obAvatarRects[MAX_AVATARS];
    D2D1_RECT_F obThemeRects[MAX_THEMES];
    GlassInput obFirstName, obLastName, obEmail, obPhone;
    GlassDropdown obCountry;
    GlassButton obStartBtn;

    /* Sidebar & Header Buttons */
    D2D1_RECT_F navRects[4];
    D2D1_RECT_F sideProfileRect;
    D2D1_RECT_F overviewSeeAllRect;
    GlassButton btnSideAdd;
    GlassButton btnHeroAllowance;
    GlassButton btnHeaderAllowance;
    GlassButton btnExportQuick;
    GlassButton btnEmptyAdd;

    /* Transactions Filter Widgets */
    GlassInput txSearch;
    GlassDropdown txCatDD, txMonthDD, txSortDD;

    /* Analytics Export Buttons */
    GlassButton btnAnExport, btnAnCsv;

    /* Settings Widgets */
    int setAvatar;
    int setTheme;
    D2D1_RECT_F setAvatarRects[MAX_AVATARS];
    D2D1_RECT_F setThemeRects[MAX_THEMES];
    GlassInput setFirstName, setLastName, setEmail, setPhone;
    GlassDropdown setCountry;
    GlassInput setBudgetAmt, setSavings, setMonth, setDay, setThresh;
    GlassButton btnSaveProfile, btnSaveBudget, btnDayMinus, btnDayPlus, btnLoadDemo, btnResetAll;

    /* Modal: Add / Edit Expense */
    int expEditId;
    int expCatIdx;
    D2D1_RECT_F expCatRects[MAX_CATEGORIES];
    D2D1_RECT_F expPresetRects[4];
    GlassInput expAmt, expDate, expDesc;
    GlassButton btnExpSave, btnExpCancel, btnExpDelete;
    wchar_t modalError[128];

    /* Modal: Add / Edit Monthly Allowance */
    GlassInput alwAmt, alwSavings;
    GlassButton btnAlwSave, btnAlwCancel;

    /* Modal: Report Preview */
    wchar_t reportText[16384];
    FLOAT repScrollY;
    GlassButton btnRepExport, btnRepCsv, btnRepClose;

    /* Toast */
    wchar_t toastText[96];
    FLOAT toastAnim;
    ULONGLONG toastExpireMs;
} App;

static App g_app;

/* ==================== Helpers ==================== */

static void to_wide(const char *src, wchar_t *dst, int dst_chars) {
    if (!dst || dst_chars <= 0) return;
    if (!src) { dst[0] = L'\0'; return; }
    MultiByteToWideChar(CP_UTF8, 0, src, -1, dst, dst_chars);
    dst[dst_chars - 1] = L'\0';
}

static void show_toast(const wchar_t *msg) {
    wcsncpy(g_app.toastText, msg, 95);
    g_app.toastText[95] = L'\0';
    g_app.toastExpireMs = GetTickCount64() + 2600;
}

static void format_money_w(float val, wchar_t *out, int out_chars, int decimals) {
    const char *sym = (g_app.store.profile.currency_symbol[0] != '\0')
                      ? g_app.store.profile.currency_symbol : "Rs.";
    int neg = (val < 0.0f);
    double abs_v = neg ? -(double)val : (double)val;
    char raw[64];
    snprintf(raw, sizeof(raw), decimals ? "%.2f" : "%.0f", abs_v);

    char *dot = strchr(raw, '.');
    int int_len = dot ? (int)(dot - raw) : (int)strlen(raw);
    char numBuf[64];
    int fi = 0;
    for (int i = 0; i < int_len; i++) {
        if (i > 0 && (int_len - i) % 3 == 0) numBuf[fi++] = ',';
        numBuf[fi++] = raw[i];
    }
    if (dot) {
        while (*dot && fi < 62) numBuf[fi++] = *dot++;
    }
    numBuf[fi] = '\0';

    char combined[96];
    snprintf(combined, sizeof(combined), "%s%s%s%s",
             neg ? "-" : "", sym, (strlen(sym) > 1 ? " " : ""), numBuf);
    to_wide(combined, out, out_chars);
}

static int active_theme(void) {
    if (!g_app.store.profile.is_configured) return g_app.obTheme;
    if (g_app.page == PAGE_SETTINGS) return g_app.setTheme;
    return g_app.store.profile.accent_theme;
}

static void refresh_data(int resetAnim) {
    sw_compute_analytics(&g_app.store, g_app.store.budget.active_month, &g_app.analytics);

    char query[64] = "";
    ui_input_get_utf8(&g_app.txSearch, query, sizeof(query));

    char catFilter[24] = "ALL";
    if (g_app.txCatDD.selected > 0 && g_app.txCatDD.selected <= MAX_CATEGORIES) {
        snprintf(catFilter, sizeof(catFilter), "%s", SPENDWISE_CATEGORIES[g_app.txCatDD.selected - 1]);
    }
    const char *mFilter = (g_app.txMonthDD.selected == 1) ? "ALL" : g_app.store.budget.active_month;

    g_app.visibleCount = sw_filter_expenses(
        &g_app.store, mFilter, catFilter, query, g_app.visibleItems, MAX_EXPENSES
    );

    SortField sf = SORT_BY_DATE;
    SortOrder so = SORT_DESC;
    switch (g_app.txSortDD.selected) {
        case 1: sf = SORT_BY_DATE; so = SORT_ASC; break;
        case 2: sf = SORT_BY_AMOUNT; so = SORT_DESC; break;
        case 3: sf = SORT_BY_AMOUNT; so = SORT_ASC; break;
        case 4: sf = SORT_BY_CATEGORY; so = SORT_ASC; break;
        default: sf = SORT_BY_DATE; so = SORT_DESC; break;
    }
    sw_sort_expenses(g_app.visibleItems, g_app.visibleCount, sf, so);

    if (resetAnim) {
        g_app.chartAnim = 0.0f;
    }
}

static void sync_settings_from_store(void) {
    const UserProfile *p = &g_app.store.profile;
    const BudgetConfig *b = &g_app.store.budget;

    g_app.setAvatar = p->avatar_id;
    g_app.setTheme  = p->accent_theme;
    ui_input_set_utf8(&g_app.setFirstName, p->first_name);
    ui_input_set_utf8(&g_app.setLastName,  p->last_name);
    ui_input_set_utf8(&g_app.setEmail,     p->email);
    ui_input_set_utf8(&g_app.setPhone,     p->phone);
    g_app.setCountry.selected = sw_find_country_index(p->country);

    char buf[32];
    if (b->allowance_set && b->monthly_budget > 0.0f) {
        snprintf(buf, sizeof(buf), "%.0f", b->monthly_budget);
    } else {
        buf[0] = '\0';
    }
    ui_input_set_utf8(&g_app.setBudgetAmt, buf);
    if (b->savings_goal > 0.0f) {
        snprintf(buf, sizeof(buf), "%.0f", b->savings_goal);
    } else {
        buf[0] = '\0';
    }
    ui_input_set_utf8(&g_app.setSavings, buf);
    ui_input_set_utf8(&g_app.setMonth, b->active_month);
    snprintf(buf, sizeof(buf), "%d", b->current_day);
    ui_input_set_utf8(&g_app.setDay, buf);
    snprintf(buf, sizeof(buf), "%.0f", b->alert_threshold_pct);
    ui_input_set_utf8(&g_app.setThresh, buf);
}

static void switch_page(AppPage p) {
    if (g_app.page == p) return;
    g_app.page = p;
    g_app.pageAnim = 0.0f;
    g_app.txCatDD.open = 0;
    g_app.txMonthDD.open = 0;
    g_app.txSortDD.open = 0;
    g_app.setCountry.open = 0;
    if (p == PAGE_SETTINGS) {
        sync_settings_from_store();
    } else if (p == PAGE_OVERVIEW || p == PAGE_ANALYTICS) {
        g_app.chartAnim = 0.0f;
    }
}

static void open_allowance_modal(void) {
    g_app.modal = MODAL_ALLOWANCE;
    g_app.modalAnim = 0.0f;
    g_app.modalError[0] = L'\0';
    if (g_app.store.budget.allowance_set && g_app.store.budget.monthly_budget > 0.0f) {
        char buf[32];
        snprintf(buf, sizeof(buf), "%.0f", g_app.store.budget.monthly_budget);
        ui_input_set_utf8(&g_app.alwAmt, buf);
    } else {
        ui_input_set_utf8(&g_app.alwAmt, "");
    }
    if (g_app.store.budget.savings_goal > 0.0f) {
        char sbuf[32];
        snprintf(sbuf, sizeof(sbuf), "%.0f", g_app.store.budget.savings_goal);
        ui_input_set_utf8(&g_app.alwSavings, sbuf);
    } else {
        ui_input_set_utf8(&g_app.alwSavings, "");
    }
    g_app.alwAmt.focused = 1;
    g_app.alwSavings.focused = 0;
}

static void open_expense_modal(int editId) {
    g_app.modal = MODAL_EXPENSE;
    g_app.modalAnim = 0.0f;
    g_app.expEditId = editId;
    g_app.modalError[0] = L'\0';

    if (editId > 0) {
        Expense *e = sw_find_expense_by_id(&g_app.store, editId);
        if (e) {
            char amt[32];
            snprintf(amt, sizeof(amt), "%.2f", e->amount);
            ui_input_set_utf8(&g_app.expAmt, amt);
            ui_input_set_utf8(&g_app.expDate, e->date);
            ui_input_set_utf8(&g_app.expDesc, e->description);
            g_app.expCatIdx = 0;
            for (int i = 0; i < MAX_CATEGORIES; i++) {
                if (_stricmp(e->category, SPENDWISE_CATEGORIES[i]) == 0) {
                    g_app.expCatIdx = i;
                    break;
                }
            }
        }
    } else {
        char defDate[16];
        snprintf(defDate, sizeof(defDate), "%s-%02d",
                 g_app.store.budget.active_month, g_app.store.budget.current_day);
        ui_input_set_utf8(&g_app.expAmt, "");
        ui_input_set_utf8(&g_app.expDate, defDate);
        ui_input_set_utf8(&g_app.expDesc, "");
        g_app.expCatIdx = 0;
    }

    g_app.expAmt.focused = 1;
    g_app.expDate.focused = 0;
    g_app.expDesc.focused = 0;
    wcscpy(g_app.btnExpSave.label, editId > 0 ? L"Save Changes" : L"Add Expense");
    g_app.btnExpDelete.visible = (editId > 0);
}

static void open_report_modal(void) {
    g_app.modal = MODAL_REPORT;
    g_app.modalAnim = 0.0f;
    g_app.repScrollY = 0.0f;

    char tmpPath[128];
    snprintf(tmpPath, sizeof(tmpPath), "%s/SpendWise_Report_%s.txt",
             REPORTS_DIR, g_app.store.budget.active_month);
    sw_export_monthly_report(&g_app.store, &g_app.analytics, tmpPath);

    g_app.reportText[0] = L'\0';
    FILE *fp = fopen(tmpPath, "r");
    if (fp) {
        char buf[16000];
        size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
        buf[n] = '\0';
        fclose(fp);
        to_wide(buf, g_app.reportText, 16384);
    }
}

/* ==================== Initialization ==================== */

static void init_app_ui(void) {
    g_app.startMs = GetTickCount64();
    g_app.nowMs = g_app.startMs;
    g_app.hoverNav = -1;
    g_app.hoverSlice = -1;
    g_app.hoverTxRow = -1;
    g_app.pageAnim = 1.0f;
    g_app.chartAnim = 0.0f;
    g_app.navAnimY = 16.0f + 146.0f;

    for (int i = 0; i < MAX_COUNTRIES; i++) {
        to_wide(SPENDWISE_COUNTRIES[i].country, g_app.wCountryBuf[i], 40);
        g_app.wCountries[i] = g_app.wCountryBuf[i];
    }
    wcscpy(g_app.wCatFilterBuf[0], L"All Categories");
    g_app.wCatFilters[0] = g_app.wCatFilterBuf[0];
    for (int i = 0; i < MAX_CATEGORIES; i++) {
        to_wide(SPENDWISE_CATEGORIES[i], g_app.wCatFilterBuf[i + 1], 28);
        g_app.wCatFilters[i + 1] = g_app.wCatFilterBuf[i + 1];
    }

    /* Onboarding Widgets */
    ui_input_init(&g_app.obFirstName, L"First name", 22, 0);
    ui_input_init(&g_app.obLastName,  L"Last name", 22, 0);
    ui_input_init(&g_app.obEmail,     L"name@example.com (optional)", 60, 0);
    ui_input_init(&g_app.obPhone,     L"+91 98765 43210 (optional)", 22, 0);
    g_app.obFirstName.focused = 1;

    g_app.obCountry  = (GlassDropdown){ {0}, 0, MAX_COUNTRIES, g_app.wCountries, 0, -1, 0, 0 };
    g_app.obStartBtn = (GlassButton){ {0}, L"Create Profile & Continue  \x2192", GB_PRIMARY, 0, 0, 1 };

    /* Sidebar & Header Buttons */
    g_app.btnSideAdd         = (GlassButton){ {0}, L"+  Add Expense", GB_PRIMARY, 0, 0, 1 };
    g_app.btnHeroAllowance   = (GlassButton){ {0}, L"+  Add Monthly Allowance", GB_PRIMARY, 0, 0, 0 };
    g_app.btnHeaderAllowance = (GlassButton){ {0}, L"Set Allowance", GB_GLASS, 0, 0, 1 };
    g_app.btnExportQuick     = (GlassButton){ {0}, L"Export Report", GB_GLASS, 0, 0, 1 };
    g_app.btnEmptyAdd        = (GlassButton){ {0}, L"+  Add First Expense", GB_PRIMARY, 0, 0, 1 };
    g_app.btnAnExport        = (GlassButton){ {0}, L"Preview Report (.txt)", GB_SUCCESS, 0, 0, 1 };
    g_app.btnAnCsv           = (GlassButton){ {0}, L"Export CSV", GB_GLASS, 0, 0, 1 };

    /* Transaction Filters */
    ui_input_init(&g_app.txSearch, L"Search description, category, or date...", 48, 0);
    g_app.txCatDD   = (GlassDropdown){ {0}, 0, MAX_CATEGORIES + 1, g_app.wCatFilters, 0, -1, 0, 0 };
    g_app.txMonthDD = (GlassDropdown){ {0}, 0, 2, W_MONTH_OPTIONS, 0, -1, 0, 0 };
    g_app.txSortDD  = (GlassDropdown){ {0}, 0, 5, W_SORT_OPTIONS,  0, -1, 0, 0 };

    /* Settings Widgets */
    ui_input_init(&g_app.setFirstName, L"First name", 22, 0);
    ui_input_init(&g_app.setLastName,  L"Last name", 22, 0);
    ui_input_init(&g_app.setEmail,     L"Email (optional)", 60, 0);
    ui_input_init(&g_app.setPhone,     L"Phone (optional)", 22, 0);
    ui_input_init(&g_app.setBudgetAmt, L"e.g. 7000", 12, 1);
    ui_input_init(&g_app.setSavings,   L"0 (optional)", 12, 1);
    ui_input_init(&g_app.setMonth,     L"YYYY-MM", 7, 0);
    ui_input_init(&g_app.setDay,       L"15", 2, 1);
    ui_input_init(&g_app.setThresh,    L"80", 3, 1);
    g_app.setCountry = (GlassDropdown){ {0}, 0, MAX_COUNTRIES, g_app.wCountries, 0, -1, 0, 0 };

    g_app.btnSaveProfile = (GlassButton){ {0}, L"Save Profile", GB_PRIMARY, 0, 0, 1 };
    g_app.btnSaveBudget  = (GlassButton){ {0}, L"Update Allowance & Goal", GB_PRIMARY, 0, 0, 1 };
    g_app.btnDayMinus    = (GlassButton){ {0}, L"-", GB_GLASS, 0, 0, 1 };
    g_app.btnDayPlus     = (GlassButton){ {0}, L"+", GB_GLASS, 0, 0, 1 };
    g_app.btnLoadDemo    = (GlassButton){ {0}, L"Load Demo Dataset", GB_GLASS, 0, 0, 1 };
    g_app.btnResetAll    = (GlassButton){ {0}, L"Reset All Data", GB_DANGER, 0, 0, 1 };

    /* Modals */
    ui_input_init(&g_app.expAmt,  L"0.00", 12, 1);
    ui_input_init(&g_app.expDate, L"YYYY-MM-DD", 10, 0);
    ui_input_init(&g_app.expDesc, L"What did you spend on?", 49, 0);
    g_app.btnExpSave   = (GlassButton){ {0}, L"Add Expense", GB_PRIMARY, 0, 0, 1 };
    g_app.btnExpCancel = (GlassButton){ {0}, L"Cancel", GB_GLASS, 0, 0, 1 };
    g_app.btnExpDelete = (GlassButton){ {0}, L"Delete", GB_DANGER, 0, 0, 0 };

    ui_input_init(&g_app.alwAmt,     L"Enter amount (e.g. 7000)", 12, 1);
    ui_input_init(&g_app.alwSavings, L"Optional savings reserve (e.g. 1500)", 12, 1);
    g_app.btnAlwSave   = (GlassButton){ {0}, L"Set Monthly Allowance", GB_PRIMARY, 0, 0, 1 };
    g_app.btnAlwCancel = (GlassButton){ {0}, L"Cancel", GB_GLASS, 0, 0, 1 };

    g_app.btnRepExport = (GlassButton){ {0}, L"Save Report (.txt)", GB_SUCCESS, 0, 0, 1 };
    g_app.btnRepCsv    = (GlassButton){ {0}, L"Export CSV (.csv)",  GB_GLASS,   0, 0, 1 };
    g_app.btnRepClose  = (GlassButton){ {0}, L"Close",              GB_GLASS,   0, 0, 1 };

    /* Load existing data or initialize blank with real system month/day */
    sw_load_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
    if (g_app.store.profile.is_configured) {
        sync_settings_from_store();
        refresh_data(1);
    }
}

/* ==================== Layout & Rendering ==================== */

static void draw_status_pill(D2DContext *ctx, D2D1_RECT_F r, const SpendingAnalytics *a) {
    D2D1_COLOR_F bg, fg, bd;
    const wchar_t *txt;
    if (!a->allowance_set) {
        bg = ui_rgba(59, 130, 246, 0.12f); fg = ui_rgba(29, 78, 216, 1.0f); bd = ui_rgba(59, 130, 246, 0.35f);
        txt = L"SET ALLOWANCE";
    } else if (a->status == STATUS_OVERSPENDING) {
        bg = ui_rgba(239, 68, 68, 0.14f); fg = ui_rgba(185, 28, 28, 1.0f); bd = ui_rgba(239, 68, 68, 0.45f);
        txt = L"!  OVERSPENDING";
    } else if (a->status == STATUS_CAUTION) {
        bg = ui_rgba(245, 158, 11, 0.16f); fg = ui_rgba(146, 64, 14, 1.0f); bd = ui_rgba(245, 158, 11, 0.45f);
        txt = L"!  CAUTION";
    } else {
        bg = ui_rgba(16, 185, 129, 0.14f); fg = ui_rgba(4, 120, 87, 1.0f); bd = ui_rgba(16, 185, 129, 0.45f);
        txt = L"\x2713  ON TRACK";
    }
    D2D1_ROUNDED_RECT rr = { r, (r.bottom - r.top) * 0.5f, (r.bottom - r.top) * 0.5f };
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bg);
    (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &rr, (ID2D1Brush *)ctx->solidBrush);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bd);
    (ctx->rt)->lpVtbl->Base.DrawRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &rr, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);
    d2d_draw_text(ctx, txt, r, ctx->fSmall, fg, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

static void render_onboarding(D2DContext *ctx) {
    FLOAT w = ctx->width;
    FLOAT h = ctx->height;
    int th = g_app.obTheme;

    FLOAT cardW = ui_clamp(w - 72.0f, 780.0f, 960.0f);
    FLOAT cardH = ui_clamp(h - 116.0f, 520.0f, 590.0f);
    FLOAT cx = (w - cardW) * 0.5f;
    FLOAT cy = (h - cardH) * 0.5f + 24.0f;

    /* Floating Brand Header above Card */
    d2d_draw_logo(ctx, cx + 4.0f, cy - 66.0f, 48.0f, th);
    d2d_draw_text(ctx, L"SpendWise",
                  (D2D1_RECT_F){ cx + 66.0f, cy - 70.0f, cx + 420.0f, cy - 36.0f },
                  ctx->fHero, ui_rgba(15, 23, 42, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, L"Spend Smarter, Live Lighter  \x2022  Personal Finance & Smart Allowance",
                  (D2D1_RECT_F){ cx + 66.0f, cy - 36.0f, cx + cardW, cy - 14.0f },
                  ctx->fBody, ui_rgba(71, 85, 105, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    D2D1_RECT_F cardR = { cx, cy, cx + cardW, cy + cardH };
    d2d_draw_glass_panel(ctx, cardR, 26.0f, 0.56f, ui_theme_primary(th, 1.0f), 0.16f);

    /* Left Identity Glass Well (12 Minimalist Avatars + Accents) */
    FLOAT leftW = 340.0f;
    D2D1_RECT_F leftWell = { cx + 18.0f, cy + 18.0f, cx + 18.0f + leftW, cy + cardH - 18.0f };
    d2d_draw_glass_panel(ctx, leftWell, 20.0f, 0.36f, ui_rgba(255, 255, 255, 1.0f), 0.05f);

    char fn[24] = "", ln[24] = "";
    ui_input_get_utf8(&g_app.obFirstName, fn, sizeof(fn));
    ui_input_get_utf8(&g_app.obLastName, ln, sizeof(ln));
    d2d_draw_avatar(ctx, leftWell.left + leftW * 0.5f, leftWell.top + 66.0f, 40.0f,
                    g_app.obAvatar, th, fn, ln, 1.0f);

    wchar_t wAvN[32];
    to_wide(SPENDWISE_AVATARS[g_app.obAvatar], wAvN, 32);
    d2d_draw_text(ctx, wAvN,
                  (D2D1_RECT_F){ leftWell.left + 12, leftWell.top + 114, leftWell.right - 12, leftWell.top + 136 },
                  ctx->fBodyBold, ui_theme_primary(th, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    /* 4x3 Grid of 12 Minimalist Avatars */
    FLOAT gx = leftWell.left + 26.0f;
    FLOAT gy = leftWell.top + 148.0f;
    for (int i = 0; i < MAX_AVATARS; i++) {
        int col = i % 4, row = i / 4;
        FLOAT ax = gx + col * 74.0f;
        FLOAT ay = gy + row * 66.0f;
        g_app.obAvatarRects[i] = (D2D1_RECT_F){ ax, ay, ax + 56.0f, ay + 56.0f };
        int sel = (i == g_app.obAvatar);
        d2d_draw_avatar(ctx, ax + 28.0f, ay + 28.0f, 22.0f, i, th, fn, ln, sel ? 1.0f : 0.0f);
    }

    /* 4 Accent Theme Swatches */
    d2d_draw_text(ctx, L"APPEARANCE ACCENT",
                  (D2D1_RECT_F){ leftWell.left + 24.0f, leftWell.bottom - 102.0f, leftWell.right - 20.0f, leftWell.bottom - 84.0f },
                  ctx->fLabel, ui_rgba(100, 116, 139, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    for (int t = 0; t < MAX_THEMES; t++) {
        FLOAT tx = leftWell.left + 24.0f + t * 74.0f;
        FLOAT ty = leftWell.bottom - 78.0f;
        D2D1_RECT_F tr = { tx, ty, tx + 66.0f, ty + 54.0f };
        g_app.obThemeRects[t] = tr;
        int active = (t == g_app.obTheme);

        D2D1_ROUNDED_RECT trr = { tr, 12.0f, 12.0f };
        D2D1_COLOR_F tbg = active ? ui_theme_primary(t, 0.14f) : ui_rgba(255, 255, 255, 0.52f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &tbg);
        (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &trr, (ID2D1Brush *)ctx->solidBrush);
        D2D1_COLOR_F tbd = active ? ui_theme_primary(t, 0.85f) : ui_rgba(15, 23, 42, 0.10f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &tbd);
        (ctx->rt)->lpVtbl->Base.DrawRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &trr, (ID2D1Brush *)ctx->solidBrush, 1.15f, NULL);

        D2D1_ELLIPSE dot = { { tx + 33.0f, ty + 19.0f }, 8.0f, 8.0f };
        D2D1_COLOR_F dc = ui_theme_primary(t, 1.0f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &dc);
        (ctx->rt)->lpVtbl->Base.FillEllipse((ID2D1RenderTarget *)ctx->rt, &dot, (ID2D1Brush *)ctx->solidBrush);

        d2d_draw_text(ctx, W_THEME_NAMES[t],
                      (D2D1_RECT_F){ tx, ty + 30.0f, tx + 66.0f, ty + 50.0f },
                      ctx->fSmall, ui_rgba(15, 23, 42, 0.90f),
                      DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    /* Right Form Column: First Name, Last Name, Email (opt), Phone (opt), Country (auto-currency) */
    FLOAT rx = leftWell.right + 32.0f;
    FLOAT rw = cardR.right - rx - 30.0f;
    FLOAT fy = cy + 36.0f;
    FLOAT step = 84.0f;
    FLOAT halfW = (rw - 14.0f) * 0.5f;

    d2d_draw_text(ctx, L"FIRST NAME *", (D2D1_RECT_F){ rx, fy, rx + halfW, fy + 18 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.obFirstName.rect = (D2D1_RECT_F){ rx, fy + 22.0f, rx + halfW, fy + 62.0f };

    d2d_draw_text(ctx, L"LAST NAME", (D2D1_RECT_F){ rx + halfW + 14.0f, fy, rx + rw, fy + 18 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.obLastName.rect = (D2D1_RECT_F){ rx + halfW + 14.0f, fy + 22.0f, rx + rw, fy + 62.0f };

    d2d_draw_text(ctx, L"EMAIL ID (OPTIONAL)", (D2D1_RECT_F){ rx, fy + step, rx + rw, fy + step + 18 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.obEmail.rect = (D2D1_RECT_F){ rx, fy + step + 22.0f, rx + rw, fy + step + 62.0f };

    d2d_draw_text(ctx, L"PHONE NUMBER (OPTIONAL)", (D2D1_RECT_F){ rx, fy + 2 * step, rx + rw, fy + 2 * step + 18 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.obPhone.rect = (D2D1_RECT_F){ rx, fy + 2 * step + 22.0f, rx + rw, fy + 2 * step + 62.0f };

    d2d_draw_text(ctx, L"COUNTRY (AUTO-SELECTS CURRENCY)", (D2D1_RECT_F){ rx, fy + 3 * step, rx + rw, fy + 3 * step + 18 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.obCountry.rect = (D2D1_RECT_F){ rx, fy + 3 * step + 22.0f, rx + rw, fy + 3 * step + 62.0f };

    /* Live currency preview pill under Country */
    const CountryPreset *cp = &SPENDWISE_COUNTRIES[g_app.obCountry.selected];
    wchar_t wCurInfo[64], wCC[12], wCS[12];
    to_wide(cp->currency_code, wCC, 12);
    to_wide(cp->currency_symbol, wCS, 12);
    swprintf(wCurInfo, 64, L"Detected Currency: %ls (%ls)  \x2022  Allowance is set after launch", wCC, wCS);
    d2d_draw_text(ctx, wCurInfo,
                  (D2D1_RECT_F){ rx + 2.0f, fy + 3 * step + 68.0f, rx + rw, fy + 3 * step + 90.0f },
                  ctx->fSmall, ui_theme_primary(th, 0.95f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    FLOAT btnY = cardR.bottom - 68.0f;
    g_app.obStartBtn.rect = (D2D1_RECT_F){ rx, btnY, rx + rw, btnY + 46.0f };

    d2d_draw_glass_input(ctx, &g_app.obFirstName, th, g_app.nowMs);
    d2d_draw_glass_input(ctx, &g_app.obLastName,  th, g_app.nowMs);
    d2d_draw_glass_input(ctx, &g_app.obEmail,     th, g_app.nowMs);
    d2d_draw_glass_input(ctx, &g_app.obPhone,     th, g_app.nowMs);
    d2d_draw_glass_dropdown(ctx, &g_app.obCountry, th, 0);
    d2d_draw_glass_button(ctx, &g_app.obStartBtn, th);

    d2d_draw_glass_dropdown(ctx, &g_app.obCountry, th, 1);
}

static void render_sidebar(D2DContext *ctx, FLOAT sideW) {
    int th = active_theme();
    D2D1_RECT_F sb = { 16.0f, 16.0f, 16.0f + sideW, ctx->height - 16.0f };
    d2d_draw_glass_panel(ctx, sb, 24.0f, 0.56f, ui_theme_primary(th, 1.0f), 0.12f);

    /* Fintech Logo Lockup */
    d2d_draw_logo(ctx, sb.left + 16.0f, sb.top + 20.0f, 40.0f, th);
    d2d_draw_text(ctx, L"SpendWise",
                  (D2D1_RECT_F){ sb.left + 64.0f, sb.top + 18.0f, sb.right - 10.0f, sb.top + 42.0f },
                  ctx->fTitle, ui_rgba(15, 23, 42, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, L"Spend Smarter, Live Lighter",
                  (D2D1_RECT_F){ sb.left + 64.0f, sb.top + 42.0f, sb.right - 10.0f, sb.top + 59.0f },
                  ctx->fSmall, ui_theme_primary(th, 0.92f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    /* Primary Add Expense CTA */
    g_app.btnSideAdd.rect = (D2D1_RECT_F){ sb.left + 16.0f, sb.top + 82.0f, sb.right - 16.0f, sb.top + 124.0f };
    d2d_draw_glass_button(ctx, &g_app.btnSideAdd, th);

    /* Sliding Active Pill */
    FLOAT navTop = sb.top + 146.0f;
    FLOAT navStep = 48.0f;
    FLOAT pillY = (g_app.navAnimY < navTop - 10.0f) ? (navTop + (FLOAT)g_app.page * navStep) : g_app.navAnimY;
    D2D1_ROUNDED_RECT activePill = {
        { sb.left + 14.0f, pillY, sb.right - 14.0f, pillY + 40.0f },
        12.0f, 12.0f
    };
    D2D1_COLOR_F pillBg = ui_theme_primary(th, 0.12f);
    D2D1_COLOR_F pillBd = ui_theme_primary(th, 0.30f);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &pillBg);
    (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &activePill, (ID2D1Brush *)ctx->solidBrush);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &pillBd);
    (ctx->rt)->lpVtbl->Base.DrawRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &activePill, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);

    for (int i = 0; i < 4; i++) {
        FLOAT ny = navTop + i * navStep;
        D2D1_RECT_F nr = { sb.left + 14.0f, ny, sb.right - 14.0f, ny + 40.0f };
        g_app.navRects[i] = nr;
        int isCur = (g_app.page == (AppPage)i);

        if (!isCur && g_app.hoverNav == i) {
            D2D1_ROUNDED_RECT hr = { nr, 12.0f, 12.0f };
            D2D1_COLOR_F hc = ui_rgba(15, 23, 42, 0.05f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &hc);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &hr, (ID2D1Brush *)ctx->solidBrush);
        }

        D2D1_COLOR_F icCol = isCur ? ui_theme_primary(th, 1.0f) : ui_rgba(100, 116, 139, 0.95f);
        d2d_draw_nav_icon(ctx, i, nr.left + 22.0f, ny + 20.0f, 15.0f, icCol);
        d2d_draw_text(ctx, W_NAV_LABELS[i],
                      (D2D1_RECT_F){ nr.left + 44.0f, ny, nr.right - 10.0f, ny + 40.0f },
                      isCur ? ctx->fBodyBold : ctx->fBody,
                      isCur ? ui_rgba(15, 23, 42, 1.0f) : ui_rgba(71, 85, 105, 0.95f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    /* Bottom Profile Glass Card */
    const UserProfile *p = &g_app.store.profile;
    D2D1_RECT_F pr = { sb.left + 14.0f, sb.bottom - 74.0f, sb.right - 14.0f, sb.bottom - 14.0f };
    g_app.sideProfileRect = pr;
    d2d_draw_glass_panel(ctx, pr, 16.0f, 0.50f, ui_theme_primary(th, 1.0f), 0.15f);
    d2d_draw_avatar(ctx, pr.left + 28.0f, pr.top + 30.0f, 19.0f, p->avatar_id, th,
                    p->first_name, p->last_name, 0.0f);

    char fullN[56];
    sw_format_full_name(p, fullN, sizeof(fullN));
    wchar_t wName[56], wLoc[64], wCountry[36], wCur[12];
    to_wide(fullN, wName, 56);
    to_wide(p->country, wCountry, 36);
    to_wide(p->currency_code, wCur, 12);
    swprintf(wLoc, 64, L"%ls \x2022 %ls", wCountry, wCur);

    d2d_draw_text(ctx, wName, (D2D1_RECT_F){ pr.left + 54.0f, pr.top + 10.0f, pr.right - 10.0f, pr.top + 31.0f },
                  ctx->fBodyBold, ui_rgba(15, 23, 42, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, wLoc, (D2D1_RECT_F){ pr.left + 54.0f, pr.top + 30.0f, pr.right - 10.0f, pr.bottom - 8.0f },
                  ctx->fSmall, ui_theme_primary(th, 0.95f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

static void render_overview_page(D2DContext *ctx, D2D1_RECT_F area) {
    int th = active_theme();
    const SpendingAnalytics *a = &g_app.analytics;
    FLOAT x0 = area.left, y0 = area.top, w = area.right - area.left, h = area.bottom - area.top;
    FLOAT ease = ui_ease_out(g_app.chartAnim);

    FLOAT heroW = (w - 16.0f) * 0.50f;
    FLOAT topH = 216.0f;
    D2D1_RECT_F heroR = { x0, y0, x0 + heroW, y0 + topH };
    d2d_draw_glass_panel(ctx, heroR, 22.0f, 0.60f, ui_theme_primary(th, 1.0f), 0.34f);

    char mTitle[32];
    sw_format_month_title(g_app.store.budget.active_month, mTitle, sizeof(mTitle));
    wchar_t wmTitle[32];
    to_wide(mTitle, wmTitle, 32);

    d2d_draw_text(ctx, L"SAFE DAILY ALLOWANCE LIMIT",
                  (D2D1_RECT_F){ heroR.left + 24.0f, heroR.top + 20.0f, heroR.right - 160.0f, heroR.top + 38.0f },
                  ctx->fLabel, ui_theme_primary(th, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    draw_status_pill(ctx, (D2D1_RECT_F){ heroR.right - 144.0f, heroR.top + 16.0f, heroR.right - 20.0f, heroR.top + 42.0f }, a);

    if (!a->allowance_set) {
        g_app.btnHeroAllowance.visible = 1;
        wchar_t wPromptTitle[64], wPromptDesc[140];
        swprintf(wPromptTitle, 64, L"Set %ls Allowance", wmTitle);
        swprintf(wPromptDesc, 140,
                 L"Today is day %d of %d (%d days remaining). Add your monthly allowance to divide it safely across remaining days.",
                 a->current_day, a->days_in_month, a->days_remaining);

        d2d_draw_text(ctx, wPromptTitle,
                      (D2D1_RECT_F){ heroR.left + 24.0f, heroR.top + 46.0f, heroR.right - 24.0f, heroR.top + 88.0f },
                      ctx->fTitle, ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_text(ctx, wPromptDesc,
                      (D2D1_RECT_F){ heroR.left + 24.0f, heroR.top + 90.0f, heroR.right - 24.0f, heroR.top + 140.0f },
                      ctx->fBody, ui_rgba(71, 85, 105, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        g_app.btnHeroAllowance.rect = (D2D1_RECT_F){ heroR.left + 24.0f, heroR.bottom - 62.0f, heroR.left + 256.0f, heroR.bottom - 20.0f };
        d2d_draw_glass_button(ctx, &g_app.btnHeroAllowance, th);
    } else {
        g_app.btnHeroAllowance.visible = 0;
        wchar_t wSafe[40];
        format_money_w(g_app.animSafe, wSafe, 40, 0);
        wcscat(wSafe, L" / day");
        d2d_draw_text(ctx, wSafe,
                      (D2D1_RECT_F){ heroR.left + 24.0f, heroR.top + 46.0f, heroR.right - 24.0f, heroR.top + 96.0f },
                      ctx->fHero, ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        wchar_t wAlert[180];
        to_wide(a->alert_message, wAlert, 180);
        d2d_draw_text(ctx, wAlert,
                      (D2D1_RECT_F){ heroR.left + 24.0f, heroR.top + 98.0f, heroR.right - 24.0f, heroR.top + 140.0f },
                      ctx->fBody, ui_rgba(71, 85, 105, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        wchar_t wPctLine[96];
        if (a->savings_goal > 0.0f) {
            wchar_t wSav[32];
            format_money_w(a->savings_goal, wSav, 32, 0);
            swprintf(wPctLine, 96, L"%.1f%% spendable used  \x2022  %d days left  \x2022  Goal: %ls saved",
                     a->budget_used_pct * ease, a->days_remaining, wSav);
        } else {
            swprintf(wPctLine, 96, L"%.1f%% used  \x2022  %d remaining day(s) in %ls",
                     a->budget_used_pct * ease, a->days_remaining, wmTitle);
        }
        d2d_draw_text(ctx, wPctLine,
                      (D2D1_RECT_F){ heroR.left + 24.0f, heroR.bottom - 52.0f, heroR.right - 24.0f, heroR.bottom - 34.0f },
                      ctx->fSmall, ui_rgba(100, 116, 139, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        D2D1_RECT_F trkR = { heroR.left + 24.0f, heroR.bottom - 28.0f, heroR.right - 24.0f, heroR.bottom - 18.0f };
        D2D1_ROUNDED_RECT trkRR = { trkR, 5.0f, 5.0f };
        D2D1_COLOR_F trkBg = ui_rgba(15, 23, 42, 0.08f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &trkBg);
        (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &trkRR, (ID2D1Brush *)ctx->solidBrush);

        FLOAT fillRatio = ui_clamp((a->budget_used_pct / 100.0f) * ease, 0.0f, 1.0f);
        if (fillRatio > 0.005f) {
            FLOAT fw = (trkR.right - trkR.left) * fillRatio;
            if (fw < 10.0f) fw = 10.0f;
            D2D1_ROUNDED_RECT fRR = { { trkR.left, trkR.top, trkR.left + fw, trkR.bottom }, 5.0f, 5.0f };
            D2D1_COLOR_F barC = (a->status == STATUS_OVERSPENDING) ? ui_rgba(220, 38, 38, 1.0f)
                              : (a->status == STATUS_CAUTION ? ui_rgba(217, 119, 6, 1.0f) : ui_rgba(5, 150, 105, 1.0f));
            ID2D1LinearGradientBrush *pb = d2d_make_linear_grad(
                (ID2D1RenderTarget *)ctx->rt,
                (D2D1_POINT_2F){ trkR.left, trkR.top }, (D2D1_POINT_2F){ trkR.left + fw, trkR.top },
                barC, ui_theme_light(th, 1.0f)
            );
            if (pb) {
                (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &fRR, (ID2D1Brush *)pb);
                ID2D1LinearGradientBrush_Release(pb);
            }
        }
        /* Caution threshold tick notch on progress track */
        FLOAT thrPct = ui_clamp(g_app.store.budget.alert_threshold_pct / 100.0f, 0.1f, 0.98f);
        FLOAT notchX = trkR.left + (trkR.right - trkR.left) * thrPct;
        d2d_draw_hairline(ctx, notchX, trkR.top - 3.0f, notchX, trkR.bottom + 3.0f, 0.32f);
    }

    /* Top Right: 3 Metric Cards */
    FLOAT rx = heroR.right + 16.0f;
    FLOAT rw = area.right - rx;
    FLOAT halfW = (rw - 14.0f) * 0.5f;
    FLOAT cardH = (topH - 14.0f) * 0.5f;

    D2D1_RECT_F k1 = { rx, y0, rx + halfW, y0 + cardH };
    D2D1_RECT_F k2 = { rx + halfW + 14.0f, y0, area.right, y0 + cardH };
    D2D1_RECT_F k3 = { rx, y0 + cardH + 14.0f, area.right, y0 + topH };

    d2d_draw_glass_panel(ctx, k1, 18.0f, 0.48f, ui_theme_primary(th, 1.0f), 0.14f);
    d2d_draw_glass_panel(ctx, k2, 18.0f, 0.48f, ui_rgba(234, 88, 12, 1.0f), 0.12f);
    d2d_draw_glass_panel(ctx, k3, 18.0f, 0.48f, ui_rgba(5, 150, 105, 1.0f), 0.14f);

    wchar_t vBud[32], vSp[32], vRem[32], wSubBud[48], wSubRem[80], wAvg[32];
    if (a->allowance_set) {
        format_money_w(g_app.animBudget, vBud, 32, 0);
        FLOAT remTarget = (a->savings_goal > 0.0f) ? a->spendable_remaining : g_app.animRem;
        format_money_w(remTarget, vRem, 32, 0);
        if (a->savings_goal > 0.0f) {
            wchar_t wSpCap[32];
            format_money_w(a->spendable_budget, wSpCap, 32, 0);
            swprintf(wSubBud, 48, L"Spendable: %ls", wSpCap);
        } else {
            wcscpy(wSubBud, wmTitle);
        }
    } else {
        wcscpy(vBud, L"Not set");
        wcscpy(vRem, L"--");
        wcscpy(wSubBud, L"Click Set Allowance");
    }
    format_money_w(g_app.animSpent, vSp, 32, 0);
    format_money_w(a->avg_daily_spend, wAvg, 32, 0);

    d2d_draw_text(ctx, L"MONTH ALLOWANCE", (D2D1_RECT_F){ k1.left + 18, k1.top + 14, k1.right - 14, k1.top + 32 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, vBud, (D2D1_RECT_F){ k1.left + 18, k1.top + 36, k1.right - 14, k1.top + 74 }, ctx->fDisplay, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, wSubBud, (D2D1_RECT_F){ k1.left + 18, k1.bottom - 28, k1.right - 14, k1.bottom - 10 }, ctx->fSmall, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    d2d_draw_text(ctx, L"SPENT THIS MONTH", (D2D1_RECT_F){ k2.left + 18, k2.top + 14, k2.right - 14, k2.top + 32 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, vSp, (D2D1_RECT_F){ k2.left + 18, k2.top + 36, k2.right - 14, k2.top + 74 }, ctx->fDisplay, ui_rgba(217, 119, 6, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    wchar_t wTxC[32]; swprintf(wTxC, 32, L"%d transaction(s)", a->transaction_count);
    d2d_draw_text(ctx, wTxC, (D2D1_RECT_F){ k2.left + 18, k2.bottom - 28, k2.right - 14, k2.bottom - 10 }, ctx->fSmall, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    d2d_draw_text(ctx, (a->savings_goal > 0.0f) ? L"SPENDABLE REMAINING" : L"REMAINING BALANCE",
                  (D2D1_RECT_F){ k3.left + 18, k3.top + 14, k3.right - 14, k3.top + 32 },
                  ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    FLOAT remCheck = (a->savings_goal > 0.0f) ? a->spendable_remaining : a->remaining_balance;
    d2d_draw_text(ctx, vRem, (D2D1_RECT_F){ k3.left + 18, k3.top + 36, k3.left + 210, k3.top + 76 }, ctx->fDisplay,
                  (!a->allowance_set) ? ui_rgba(100, 116, 139, 1.0f) : ((remCheck >= 0.0f) ? ui_rgba(5, 150, 105, 1.0f) : ui_rgba(220, 38, 38, 1.0f)),
                  DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    if (a->savings_goal > 0.0f && a->allowance_set) {
        wchar_t wSav2[32];
        format_money_w(a->savings_goal, wSav2, 32, 0);
        swprintf(wSubRem, 80, L"Daily avg: %ls/d  \x2022  Savings Reserve: %ls", wAvg, wSav2);
    } else {
        swprintf(wSubRem, 80, L"Daily avg: %ls/day  \x2022  Day %d of %d", wAvg, a->current_day, a->days_in_month);
    }
    d2d_draw_text(ctx, wSubRem, (D2D1_RECT_F){ k3.left + 18, k3.bottom - 26, k3.right - 18, k3.bottom - 8 }, ctx->fSmall, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    /* Bottom Row */
    FLOAT botTop = y0 + topH + 16.0f;
    FLOAT botH = h - topH - 16.0f;
    D2D1_RECT_F catR = { x0, botTop, x0 + heroW, botTop + botH };
    D2D1_RECT_F recR = { rx, botTop, area.right, botTop + botH };

    d2d_draw_glass_panel(ctx, catR, 22.0f, 0.48f, ui_rgba(255, 255, 255, 1.0f), 0.05f);
    d2d_draw_glass_panel(ctx, recR, 22.0f, 0.48f, ui_rgba(255, 255, 255, 1.0f), 0.05f);

    d2d_draw_text(ctx, L"Category Breakdown", (D2D1_RECT_F){ catR.left + 22, catR.top + 14, catR.right - 22, catR.top + 38 },
                  ctx->fSection, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_hairline(ctx, catR.left + 22, catR.top + 44, catR.right - 22, catR.top + 44, 0.07f);

    FLOAT dR = ui_clamp((botH - 84.0f) * 0.42f, 54.0f, 82.0f);
    d2d_draw_donut_chart(ctx, catR.left + 28.0f + dR, catR.top + 54.0f + dR, dR, dR * 0.62f,
                         a, ease, g_app.hoverSlice, th);

    FLOAT lx = catR.left + 44.0f + dR * 2.0f;
    FLOAT ly = catR.top + 56.0f;
    for (int i = 0; i < a->category_count && i < 5; i++) {
        if (ly + 32.0f > catR.bottom - 14.0f) break;
        const CategorySummary *c = &a->categories[i];
        D2D1_COLOR_F cc = ui_cat_color(c->category, 1.0f);
        wchar_t wc[24], wa[32];
        to_wide(c->category, wc, 24);
        format_money_w(c->total, wa, 32, 0);

        D2D1_ELLIPSE dot = { { lx + 5.0f, ly + 9.0f }, 4.5f, 4.5f };
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &cc);
        (ctx->rt)->lpVtbl->Base.FillEllipse((ID2D1RenderTarget *)ctx->rt, &dot, (ID2D1Brush *)ctx->solidBrush);

        d2d_draw_text(ctx, wc, (D2D1_RECT_F){ lx + 16, ly, catR.right - 90, ly + 18 }, ctx->fBodyBold, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_text(ctx, wa, (D2D1_RECT_F){ lx + 80, ly, catR.right - 22, ly + 18 }, ctx->fSmall, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        FLOAT bw = catR.right - 22.0f - (lx + 16.0f);
        D2D1_ROUNDED_RECT bt = { { lx + 16, ly + 21, lx + 16 + bw, ly + 26 }, 2.5f, 2.5f };
        D2D1_COLOR_F btCol = ui_rgba(15, 23, 42, 0.07f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &btCol);
        (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &bt, (ID2D1Brush *)ctx->solidBrush);
        FLOAT fw = bw * (c->percentage / 100.0f) * ease;
        if (c->total > 0.0f && fw < 5.0f) fw = 5.0f;
        if (fw > 0.0f) {
            D2D1_ROUNDED_RECT bf = { { lx + 16, ly + 21, lx + 16 + fw, ly + 26 }, 2.5f, 2.5f };
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &cc);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &bf, (ID2D1Brush *)ctx->solidBrush);
        }
        ly += 38.0f;
    }

    /* Recent Activity Card */
    d2d_draw_text(ctx, L"Recent Activity", (D2D1_RECT_F){ recR.left + 22, recR.top + 14, recR.right - 120, recR.top + 38 },
                  ctx->fSection, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.overviewSeeAllRect = (D2D1_RECT_F){ recR.right - 108, recR.top + 12, recR.right - 18, recR.top + 40 };
    d2d_draw_text(ctx, L"View All \x2192", g_app.overviewSeeAllRect, ctx->fSmall, ui_theme_primary(th, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_hairline(ctx, recR.left + 22, recR.top + 44, recR.right - 22, recR.top + 44, 0.07f);

    if (g_app.store.count == 0) {
        d2d_draw_text(ctx, L"No expenses recorded yet",
                      (D2D1_RECT_F){ recR.left + 24, recR.top + 96, recR.right - 24, recR.top + 124 },
                      ctx->fBodyBold, ui_rgba(15, 23, 42, 0.90f),
                      DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_text(ctx, L"Tap below to record your first expense with amount, category, and description.",
                      (D2D1_RECT_F){ recR.left + 32, recR.top + 126, recR.right - 32, recR.top + 166 },
                      ctx->fSmall, ui_rgba(100, 116, 139, 0.95f),
                      DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        g_app.btnEmptyAdd.rect = (D2D1_RECT_F){ (recR.left + recR.right) * 0.5f - 102.0f, recR.top + 180.0f,
                                                (recR.left + recR.right) * 0.5f + 102.0f, recR.top + 220.0f };
        g_app.btnEmptyAdd.visible = 1;
        d2d_draw_glass_button(ctx, &g_app.btnEmptyAdd, th);
    } else {
        g_app.btnEmptyAdd.visible = 0;
        Expense recent[MAX_EXPENSES];
        int rn = sw_filter_expenses(&g_app.store, "ALL", "ALL", NULL, recent, MAX_EXPENSES);
        sw_sort_expenses(recent, rn, SORT_BY_DATE, SORT_DESC);

        FLOAT ry = recR.top + 54.0f;
        for (int i = 0; i < rn && ry + 48.0f <= recR.bottom - 12.0f; i++) {
            const Expense *e = &recent[i];
            D2D1_RECT_F rr = { recR.left + 16, ry, recR.right - 16, ry + 44.0f };
            D2D1_ROUNDED_RECT rowBg = { rr, 12.0f, 12.0f };
            D2D1_COLOR_F rcCol = ui_rgba(255, 255, 255, 0.50f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &rcCol);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &rowBg, (ID2D1Brush *)ctx->solidBrush);

            D2D1_COLOR_F catC = ui_cat_color(e->category, 1.0f);
            D2D1_ROUNDED_RECT badge = { { rr.left + 8, rr.top + 7, rr.left + 38, rr.bottom - 7 }, 9.0f, 9.0f };
            D2D1_COLOR_F bgC = ui_cat_color(e->category, 0.14f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bgC);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &badge, (ID2D1Brush *)ctx->solidBrush);
            d2d_draw_cat_icon(ctx, e->category, rr.left + 23.0f, ry + 22.0f, 15.0f, catC);

            wchar_t wDesc[64], wMeta[48], wCat[24], wDt[16], wAmt[32];
            to_wide(e->description, wDesc, 64);
            to_wide(e->category, wCat, 24);
            to_wide(e->date, wDt, 16);
            swprintf(wMeta, 48, L"%ls  \x2022  %ls", wCat, wDt);
            format_money_w(e->amount, wAmt, 32, 1);

            d2d_draw_text(ctx, wDesc, (D2D1_RECT_F){ rr.left + 48, rr.top + 4, rr.right - 110, rr.top + 24 },
                          ctx->fBodyBold, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            d2d_draw_text(ctx, wMeta, (D2D1_RECT_F){ rr.left + 48, rr.top + 22, rr.right - 110, rr.bottom - 4 },
                          ctx->fSmall, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            d2d_draw_text(ctx, wAmt, (D2D1_RECT_F){ rr.right - 120, rr.top, rr.right - 12, rr.bottom },
                          ctx->fBodyBold, ui_theme_primary(th, 1.0f), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            ry += 50.0f;
        }
    }
}

static void render_transactions_page(D2DContext *ctx, D2D1_RECT_F area) {
    int th = active_theme();
    FLOAT x0 = area.left, y0 = area.top, w = area.right - area.left;

    D2D1_RECT_F barR = { x0, y0, area.right, y0 + 62.0f };
    d2d_draw_glass_panel(ctx, barR, 18.0f, 0.50f, ui_rgba(255, 255, 255, 1.0f), 0.05f);

    FLOAT ddW = 148.0f, mW = 128.0f, sW = 156.0f;
    FLOAT searchW = w - (ddW + mW + sW + 64.0f);
    if (searchW < 140.0f) searchW = 140.0f;

    g_app.txSearch.rect  = (D2D1_RECT_F){ x0 + 14.0f, y0 + 12.0f, x0 + 14.0f + searchW, y0 + 50.0f };
    g_app.txCatDD.rect   = (D2D1_RECT_F){ g_app.txSearch.rect.right + 10.0f, y0 + 12.0f, g_app.txSearch.rect.right + 10.0f + ddW, y0 + 50.0f };
    g_app.txMonthDD.rect = (D2D1_RECT_F){ g_app.txCatDD.rect.right + 10.0f,  y0 + 12.0f, g_app.txCatDD.rect.right + 10.0f + mW,  y0 + 50.0f };
    g_app.txSortDD.rect  = (D2D1_RECT_F){ g_app.txMonthDD.rect.right + 10.0f, y0 + 12.0f, barR.right - 14.0f, y0 + 50.0f };

    d2d_draw_glass_input(ctx, &g_app.txSearch, th, g_app.nowMs);
    d2d_draw_glass_dropdown(ctx, &g_app.txCatDD, th, 0);
    d2d_draw_glass_dropdown(ctx, &g_app.txMonthDD, th, 0);
    d2d_draw_glass_dropdown(ctx, &g_app.txSortDD, th, 0);

    D2D1_RECT_F listCard = { x0, y0 + 76.0f, area.right, area.bottom };
    d2d_draw_glass_panel(ctx, listCard, 22.0f, 0.48f, ui_rgba(255, 255, 255, 1.0f), 0.05f);

    D2D1_RECT_F hdr = { listCard.left + 16, listCard.top + 12, listCard.right - 16, listCard.top + 40 };
    d2d_draw_text(ctx, L"CATEGORY & DESCRIPTION", (D2D1_RECT_F){ hdr.left + 14, hdr.top, hdr.left + 320, hdr.bottom }, ctx->fLabel, ui_rgba(100, 116, 139, 0.95f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, L"DATE", (D2D1_RECT_F){ hdr.right - 340, hdr.top, hdr.right - 220, hdr.bottom }, ctx->fLabel, ui_rgba(100, 116, 139, 0.95f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, L"AMOUNT", (D2D1_RECT_F){ hdr.right - 220, hdr.top, hdr.right - 108, hdr.bottom }, ctx->fLabel, ui_rgba(100, 116, 139, 0.95f), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, L"ACTIONS", (D2D1_RECT_F){ hdr.right - 100, hdr.top, hdr.right - 10, hdr.bottom }, ctx->fLabel, ui_rgba(100, 116, 139, 0.95f), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_hairline(ctx, listCard.left + 18, listCard.top + 42, listCard.right - 18, listCard.top + 42, 0.07f);

    D2D1_RECT_F viewR = { listCard.left + 12, listCard.top + 46, listCard.right - 12, listCard.bottom - 14 };
    if (g_app.visibleCount == 0) {
        d2d_draw_text(ctx, L"No matching transactions found.",
                      (D2D1_RECT_F){ viewR.left, viewR.top + 70, viewR.right, viewR.top + 104 },
                      ctx->fTitle, ui_rgba(15, 23, 42, 0.90f),
                      DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_text(ctx, L"Click '+ Add Expense' in the sidebar or adjust your search filters.",
                      (D2D1_RECT_F){ viewR.left, viewR.top + 106, viewR.right, viewR.top + 136 },
                      ctx->fBody, ui_rgba(100, 116, 139, 0.90f),
                      DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    } else {
        FLOAT rowH = 54.0f;
        FLOAT contentH = g_app.visibleCount * rowH;
        FLOAT viewH = viewR.bottom - viewR.top;
        FLOAT maxScroll = (contentH > viewH) ? (contentH - viewH) : 0.0f;
        g_app.txTargetScrollY = ui_clamp(g_app.txTargetScrollY, 0.0f, maxScroll);
        g_app.txScrollY = ui_clamp(g_app.txScrollY, 0.0f, maxScroll);

        (ctx->rt)->lpVtbl->Base.PushAxisAlignedClip((ID2D1RenderTarget *)ctx->rt, &viewR, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

        for (int i = 0; i < g_app.visibleCount; i++) {
            FLOAT ry = viewR.top + i * rowH - g_app.txScrollY;
            if (ry + rowH < viewR.top || ry > viewR.bottom) continue;

            const Expense *e = &g_app.visibleItems[i];
            D2D1_RECT_F rr = { viewR.left + 4, ry + 3, viewR.right - 14, ry + rowH - 3 };
            int hovered = (g_app.hoverTxRow == i);

            D2D1_ROUNDED_RECT rowRR = { rr, 12.0f, 12.0f };
            D2D1_COLOR_F rbg = hovered ? ui_rgba(255, 255, 255, 0.86f) : ui_rgba(255, 255, 255, 0.45f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &rbg);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &rowRR, (ID2D1Brush *)ctx->solidBrush);
            if (hovered) {
                D2D1_COLOR_F rbd = ui_theme_primary(th, 0.38f);
                ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &rbd);
                (ctx->rt)->lpVtbl->Base.DrawRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &rowRR, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);
            }

            D2D1_COLOR_F cc = ui_cat_color(e->category, 1.0f);
            D2D1_ROUNDED_RECT badge = { { rr.left + 10, rr.top + 8, rr.left + 42, rr.bottom - 8 }, 10.0f, 10.0f };
            D2D1_COLOR_F cbg = ui_cat_color(e->category, 0.14f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &cbg);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &badge, (ID2D1Brush *)ctx->solidBrush);
            d2d_draw_cat_icon(ctx, e->category, rr.left + 26.0f, (rr.top + rr.bottom) * 0.5f, 15.0f, cc);

            wchar_t wDesc[64], wCat[24], wDt[16], wAmt[32];
            to_wide(e->description, wDesc, 64);
            to_wide(e->category, wCat, 24);
            to_wide(e->date, wDt, 16);
            format_money_w(e->amount, wAmt, 32, 1);

            d2d_draw_text(ctx, wDesc, (D2D1_RECT_F){ rr.left + 54, rr.top + 5, rr.right - 350, rr.top + 26 },
                          ctx->fBodyBold, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            d2d_draw_text(ctx, wCat, (D2D1_RECT_F){ rr.left + 54, rr.top + 24, rr.right - 350, rr.bottom - 4 },
                          ctx->fSmall, cc, DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            d2d_draw_text(ctx, wDt, (D2D1_RECT_F){ rr.right - 340, rr.top, rr.right - 220, rr.bottom },
                          ctx->fBody, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            d2d_draw_text(ctx, wAmt, (D2D1_RECT_F){ rr.right - 220, rr.top, rr.right - 108, rr.bottom },
                          ctx->fBodyBold, ui_theme_primary(th, 1.0f), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

            D2D1_RECT_F edR  = { rr.right - 96, rr.top + 10, rr.right - 52, rr.bottom - 10 };
            D2D1_RECT_F delR = { rr.right - 46, rr.top + 10, rr.right - 8,  rr.bottom - 10 };
            D2D1_ROUNDED_RECT edRR  = { edR, 7.0f, 7.0f };
            D2D1_ROUNDED_RECT delRR = { delR, 7.0f, 7.0f };

            D2D1_COLOR_F ebg = ui_rgba(15, 23, 42, (hovered && g_app.hoverTxAction == 1) ? 0.14f : 0.06f);
            D2D1_COLOR_F dbg = ui_rgba(239, 68, 68, (hovered && g_app.hoverTxAction == 2) ? 0.22f : 0.10f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &ebg);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &edRR, (ID2D1Brush *)ctx->solidBrush);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &dbg);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &delRR, (ID2D1Brush *)ctx->solidBrush);

            d2d_draw_text(ctx, L"Edit", edR, ctx->fSmall, ui_rgba(15, 23, 42, 0.92f), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            d2d_draw_text(ctx, L"Del",  delR, ctx->fSmall, ui_rgba(185, 28, 28, 0.95f), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
        (ctx->rt)->lpVtbl->Base.PopAxisAlignedClip((ID2D1RenderTarget *)ctx->rt);

        if (maxScroll > 0.0f) {
            FLOAT thumbH = ui_clamp((viewH / contentH) * viewH, 32.0f, viewH);
            FLOAT thumbY = viewR.top + (g_app.txScrollY / maxScroll) * (viewH - thumbH);
            D2D1_ROUNDED_RECT sbR = { { viewR.right - 7, thumbY, viewR.right - 2, thumbY + thumbH }, 2.5f, 2.5f };
            D2D1_COLOR_F sbc = ui_rgba(15, 23, 42, 0.20f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &sbc);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &sbR, (ID2D1Brush *)ctx->solidBrush);
        }
    }

    d2d_draw_glass_dropdown(ctx, &g_app.txCatDD, th, 1);
    d2d_draw_glass_dropdown(ctx, &g_app.txMonthDD, th, 1);
    d2d_draw_glass_dropdown(ctx, &g_app.txSortDD, th, 1);
}

static void render_analytics_page(D2DContext *ctx, D2D1_RECT_F area) {
    int th = active_theme();
    const SpendingAnalytics *a = &g_app.analytics;
    FLOAT x0 = area.left, y0 = area.top, w = area.right - area.left, h = area.bottom - area.top;
    FLOAT ease = ui_ease_out(g_app.chartAnim);

    FLOAT leftW = (w - 16.0f) * 0.50f;
    FLOAT rx = x0 + leftW + 16.0f;
    FLOAT trendH = h * 0.43f;
    FLOAT paceH  = h * 0.36f;

    D2D1_RECT_F catCard   = { x0, y0, x0 + leftW, area.bottom };
    D2D1_RECT_F trendCard = { rx, y0, area.right, y0 + trendH };
    D2D1_RECT_F paceCard  = { rx, trendCard.bottom + 14.0f, area.right, trendCard.bottom + 14.0f + paceH };
    D2D1_RECT_F repCard   = { rx, paceCard.bottom + 14.0f, area.right, area.bottom };

    d2d_draw_glass_panel(ctx, catCard,   22.0f, 0.48f, ui_rgba(255, 255, 255, 1.0f), 0.05f);
    d2d_draw_glass_panel(ctx, trendCard, 22.0f, 0.50f, ui_theme_primary(th, 1.0f), 0.16f);
    d2d_draw_glass_panel(ctx, paceCard,  22.0f, 0.48f, ui_rgba(255, 255, 255, 1.0f), 0.08f);
    d2d_draw_glass_panel(ctx, repCard,   22.0f, 0.48f, ui_rgba(5, 150, 105, 1.0f), 0.14f);

    /* Left: All Categories Breakdown */
    d2d_draw_text(ctx, L"All Categories Breakdown", (D2D1_RECT_F){ catCard.left + 22, catCard.top + 14, catCard.right - 22, catCard.top + 38 },
                  ctx->fSection, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_hairline(ctx, catCard.left + 22, catCard.top + 44, catCard.right - 22, catCard.top + 44, 0.07f);

    FLOAT cy = catCard.top + 56.0f;
    FLOAT barW = leftW - 44.0f;
    for (int i = 0; i < a->category_count && cy + 48.0f <= catCard.bottom - 14.0f; i++) {
        const CategorySummary *c = &a->categories[i];
        D2D1_COLOR_F cc = ui_cat_color(c->category, 1.0f);
        wchar_t wName[24], wVal[48], wAmt[32];
        to_wide(c->category, wName, 24);
        format_money_w(c->total, wAmt, 32, 0);
        swprintf(wVal, 48, L"%ls  (%.1f%% \x2022 %d txns)", wAmt, c->percentage, c->count);

        d2d_draw_cat_icon(ctx, c->category, catCard.left + 30.0f, cy + 12.0f, 15.0f, cc);
        d2d_draw_text(ctx, wName, (D2D1_RECT_F){ catCard.left + 48, cy, catCard.left + 190, cy + 22 }, ctx->fBodyBold, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_text(ctx, wVal,  (D2D1_RECT_F){ catCard.left + 180, cy, catCard.right - 22, cy + 22 }, ctx->fSmall, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        D2D1_ROUNDED_RECT trk = { { catCard.left + 22, cy + 28, catCard.left + 22 + barW, cy + 36 }, 4.0f, 4.0f };
        D2D1_COLOR_F tbg = ui_rgba(15, 23, 42, 0.07f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &tbg);
        (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &trk, (ID2D1Brush *)ctx->solidBrush);
        FLOAT fw = barW * (c->percentage / 100.0f) * ease;
        if (c->total > 0.0f && fw < 8.0f) fw = 8.0f;
        if (fw > 0.0f) {
            D2D1_ROUNDED_RECT fill = { { catCard.left + 22, cy + 28, catCard.left + 22 + fw, cy + 36 }, 4.0f, 4.0f };
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &cc);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &fill, (ID2D1Brush *)ctx->solidBrush);
        }
        cy += 54.0f;
    }

    /* Top Right: Daily Spending Pulse Chart */
    d2d_draw_text(ctx, L"Daily Pulse", (D2D1_RECT_F){ trendCard.left + 22, trendCard.top + 14, trendCard.left + 140, trendCard.top + 38 },
                  ctx->fSection, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    wchar_t wSym[12], wPeakInfo[64];
    to_wide(g_app.store.profile.currency_symbol, wSym, 12);
    if (a->peak_day > 0) {
        wchar_t wPeakAmt[24];
        format_money_w(a->peak_day_amount, wPeakAmt, 24, 0);
        swprintf(wPeakInfo, 64, L"Peak: Day %d (%ls)  \x2022  %d zero days",
                 a->peak_day, wPeakAmt, a->zero_spend_days);
    } else {
        swprintf(wPeakInfo, 64, L"No spend yet  \x2022  %d days elapsed", a->current_day);
    }
    d2d_draw_text(ctx, wPeakInfo, (D2D1_RECT_F){ trendCard.left + 130, trendCard.top + 14, trendCard.right - 22, trendCard.top + 38 },
                  ctx->fSmall, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_hairline(ctx, trendCard.left + 22, trendCard.top + 42, trendCard.right - 22, trendCard.top + 42, 0.07f);

    D2D1_RECT_F chartRect = { trendCard.left + 18, trendCard.top + 50, trendCard.right - 18, trendCard.bottom - 12 };
    d2d_draw_daily_chart(ctx, chartRect, a, ease, th, wSym);

    /* Middle Right: Daily Pace vs Safe Limit */
    d2d_draw_text(ctx, L"Daily Pace vs. Safe Limit", (D2D1_RECT_F){ paceCard.left + 22, paceCard.top + 12, paceCard.right - 22, paceCard.top + 34 },
                  ctx->fSection, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_hairline(ctx, paceCard.left + 22, paceCard.top + 38, paceCard.right - 22, paceCard.top + 38, 0.07f);

    float baseBud = (a->spendable_budget > 0.0f) ? a->spendable_budget : a->monthly_budget;
    float baseline = (a->days_in_month > 0) ? (baseBud / (float)a->days_in_month) : 0.0f;
    float maxPace = baseline;
    if (a->avg_daily_spend > maxPace) maxPace = a->avg_daily_spend;
    if (a->safe_daily_limit > maxPace) maxPace = a->safe_daily_limit;
    if (maxPace < 1.0f) maxPace = 1.0f;

    struct { const wchar_t *lbl; float val; D2D1_COLOR_F col; } metrics[3] = {
        { L"Safe Daily Limit",      a->safe_daily_limit, ui_theme_primary(th, 1.0f) },
        { L"Full-Month Daily Cap",  baseline,            ui_rgba(100, 116, 139, 0.9f) },
        { L"Your Daily Spend Avg",  a->avg_daily_spend,  ui_rgba(234, 88, 12, 1.0f) }
    };

    FLOAT py = paceCard.top + 46.0f;
    FLOAT pw = (paceCard.right - paceCard.left) - 44.0f;
    for (int i = 0; i < 3; i++) {
        wchar_t wv[32];
        format_money_w(metrics[i].val, wv, 32, 0);
        wcscat(wv, L"/day");
        d2d_draw_text(ctx, metrics[i].lbl, (D2D1_RECT_F){ paceCard.left + 22, py, paceCard.right - 130, py + 18 }, ctx->fSmall, ui_rgba(51, 65, 85, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_text(ctx, wv, (D2D1_RECT_F){ paceCard.right - 150, py, paceCard.right - 22, py + 18 }, ctx->fBodyBold, metrics[i].col, DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        D2D1_ROUNDED_RECT pt = { { paceCard.left + 22, py + 20, paceCard.left + 22 + pw, py + 28 }, 4.0f, 4.0f };
        D2D1_COLOR_F tbg = ui_rgba(15, 23, 42, 0.07f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &tbg);
        (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &pt, (ID2D1Brush *)ctx->solidBrush);

        FLOAT fw = pw * (metrics[i].val / maxPace) * ease;
        if (metrics[i].val > 0.0f && fw < 8.0f) fw = 8.0f;
        if (fw > 0.0f) {
            D2D1_ROUNDED_RECT pf = { { paceCard.left + 22, py + 20, paceCard.left + 22 + fw, py + 28 }, 4.0f, 4.0f };
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &metrics[i].col);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &pf, (ID2D1Brush *)ctx->solidBrush);
        }
        py += 36.0f;
    }

    wchar_t wProj[32], wSavEst[32], wProjLine[96];
    format_money_w(a->projected_spend, wProj, 32, 0);
    format_money_w(a->projected_savings, wSavEst, 32, 0);
    if (a->allowance_set) {
        swprintf(wProjLine, 96, L"Projected Spend: %ls   \x2022   Est. Left: %ls", wProj, wSavEst);
    } else {
        swprintf(wProjLine, 96, L"Projected Month-End Spend: %ls", wProj);
    }
    d2d_draw_text(ctx, wProjLine, (D2D1_RECT_F){ paceCard.left + 22, paceCard.bottom - 28, paceCard.right - 22, paceCard.bottom - 8 },
                  ctx->fSmall, ui_rgba(15, 23, 42, 0.90f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    /* Bottom Right: Exports (.txt + .csv) */
    d2d_draw_text(ctx, L"Reports & CSV Export", (D2D1_RECT_F){ repCard.left + 22, repCard.top + 12, repCard.right - 22, repCard.top + 34 },
                  ctx->fSection, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, L"Export clean formatted monthly reports (.txt) or spreadsheet CSV ledgers.",
                  (D2D1_RECT_F){ repCard.left + 22, repCard.top + 36, repCard.right - 22, repCard.top + 56 },
                  ctx->fSmall, ui_rgba(71, 85, 105, 0.95f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    FLOAT repBtnW = ((repCard.right - repCard.left) - 56.0f) * 0.56f;
    g_app.btnAnExport.rect = (D2D1_RECT_F){ repCard.left + 22, repCard.bottom - 52, repCard.left + 22 + repBtnW, repCard.bottom - 14 };
    g_app.btnAnCsv.rect    = (D2D1_RECT_F){ repCard.left + 34 + repBtnW, repCard.bottom - 52, repCard.right - 22, repCard.bottom - 14 };
    d2d_draw_glass_button(ctx, &g_app.btnAnExport, th);
    d2d_draw_glass_button(ctx, &g_app.btnAnCsv, th);
}

static void render_settings_page(D2DContext *ctx, D2D1_RECT_F area) {
    int th = active_theme();
    FLOAT x0 = area.left, y0 = area.top, w = area.right - area.left;
    FLOAT leftW = (w - 16.0f) * 0.58f;

    D2D1_RECT_F profCard = { x0, y0, x0 + leftW, area.bottom };
    D2D1_RECT_F budCard  = { profCard.right + 16.0f, y0, area.right, area.bottom };

    d2d_draw_glass_panel(ctx, profCard, 22.0f, 0.50f, ui_theme_primary(th, 1.0f), 0.14f);
    d2d_draw_glass_panel(ctx, budCard,  22.0f, 0.50f, ui_rgba(255, 255, 255, 1.0f), 0.06f);

    d2d_draw_text(ctx, L"Profile & Minimalist Avatars", (D2D1_RECT_F){ profCard.left + 22, profCard.top + 16, profCard.right - 22, profCard.top + 40 },
                  ctx->fSection, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

    char fn[24] = "", ln[24] = "";
    ui_input_get_utf8(&g_app.setFirstName, fn, sizeof(fn));
    ui_input_get_utf8(&g_app.setLastName,  ln, sizeof(ln));

    /* 6x2 Compact Row of 12 Minimalist Avatars */
    for (int i = 0; i < MAX_AVATARS; i++) {
        int col = i % 6, row = i / 6;
        FLOAT ax = profCard.left + 22.0f + col * 52.0f;
        FLOAT ay = profCard.top + 48.0f + row * 48.0f;
        g_app.setAvatarRects[i] = (D2D1_RECT_F){ ax, ay, ax + 42.0f, ay + 42.0f };
        d2d_draw_avatar(ctx, ax + 21.0f, ay + 21.0f, 18.0f, i, th, fn, ln, (i == g_app.setAvatar) ? 1.0f : 0.0f);
    }

    for (int t = 0; t < MAX_THEMES; t++) {
        FLOAT tx = profCard.left + 22.0f + t * 108.0f;
        FLOAT ty = profCard.top + 150.0f;
        D2D1_RECT_F tr = { tx, ty, tx + 100.0f, ty + 32.0f };
        g_app.setThemeRects[t] = tr;
        int act = (t == g_app.setTheme);
        D2D1_ROUNDED_RECT rr = { tr, 10.0f, 10.0f };
        D2D1_COLOR_F bg = act ? ui_theme_primary(t, 0.14f) : ui_rgba(255, 255, 255, 0.55f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bg);
        (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &rr, (ID2D1Brush *)ctx->solidBrush);
        D2D1_COLOR_F bd = act ? ui_theme_primary(t, 0.85f) : ui_rgba(15, 23, 42, 0.10f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bd);
        (ctx->rt)->lpVtbl->Base.DrawRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &rr, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);

        D2D1_ELLIPSE dot = { { tx + 16.0f, ty + 16.0f }, 6.0f, 6.0f };
        D2D1_COLOR_F dc = ui_theme_primary(t, 1.0f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &dc);
        (ctx->rt)->lpVtbl->Base.FillEllipse((ID2D1RenderTarget *)ctx->rt, &dot, (ID2D1Brush *)ctx->solidBrush);
        d2d_draw_text(ctx, W_THEME_NAMES[t], (D2D1_RECT_F){ tx + 26, ty, tx + 96, ty + 32 },
                      ctx->fSmall, ui_rgba(15, 23, 42, 0.92f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    FLOAT fx = profCard.left + 22.0f;
    FLOAT fw = leftW - 44.0f;
    FLOAT fy = profCard.top + 196.0f;
    FLOAT stp = 66.0f;
    FLOAT half = (fw - 12.0f) * 0.5f;

    d2d_draw_text(ctx, L"FIRST NAME", (D2D1_RECT_F){ fx, fy, fx + half, fy + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setFirstName.rect = (D2D1_RECT_F){ fx, fy + 18, fx + half, fy + 52 };

    d2d_draw_text(ctx, L"LAST NAME", (D2D1_RECT_F){ fx + half + 12, fy, fx + fw, fy + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setLastName.rect = (D2D1_RECT_F){ fx + half + 12, fy + 18, fx + fw, fy + 52 };

    d2d_draw_text(ctx, L"EMAIL ID (OPTIONAL)", (D2D1_RECT_F){ fx, fy + stp, fx + fw, fy + stp + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setEmail.rect = (D2D1_RECT_F){ fx, fy + stp + 18, fx + fw, fy + stp + 52 };

    d2d_draw_text(ctx, L"PHONE NUMBER (OPTIONAL)", (D2D1_RECT_F){ fx, fy + 2 * stp, fx + fw, fy + 2 * stp + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setPhone.rect = (D2D1_RECT_F){ fx, fy + 2 * stp + 18, fx + fw, fy + 2 * stp + 52 };

    d2d_draw_text(ctx, L"COUNTRY (AUTO-SELECTS CURRENCY)", (D2D1_RECT_F){ fx, fy + 3 * stp, fx + fw, fy + 3 * stp + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setCountry.rect = (D2D1_RECT_F){ fx, fy + 3 * stp + 18, fx + fw, fy + 3 * stp + 52 };

    g_app.btnSaveProfile.rect = (D2D1_RECT_F){ fx, profCard.bottom - 56, fx + fw, profCard.bottom - 18 };

    d2d_draw_glass_input(ctx, &g_app.setFirstName, th, g_app.nowMs);
    d2d_draw_glass_input(ctx, &g_app.setLastName,  th, g_app.nowMs);
    d2d_draw_glass_input(ctx, &g_app.setEmail,     th, g_app.nowMs);
    d2d_draw_glass_input(ctx, &g_app.setPhone,     th, g_app.nowMs);
    d2d_draw_glass_dropdown(ctx, &g_app.setCountry, th, 0);
    d2d_draw_glass_button(ctx, &g_app.btnSaveProfile, th);

    /* Right: Allowance & Date Simulator */
    FLOAT bx = budCard.left + 22.0f;
    FLOAT bw = (budCard.right - budCard.left) - 44.0f;
    d2d_draw_text(ctx, L"Allowance, Savings & Date Settings", (D2D1_RECT_F){ bx, budCard.top + 14, budCard.right - 22, budCard.top + 38 },
                  ctx->fSection, ui_rgba(15, 23, 42, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_hairline(ctx, bx, budCard.top + 42, budCard.right - 22, budCard.top + 42, 0.07f);

    FLOAT by = budCard.top + 54.0f;
    FLOAT bhalf = (bw - 10.0f) * 0.5f;
    d2d_draw_text(ctx, L"MONTHLY ALLOWANCE", (D2D1_RECT_F){ bx, by, bx + bhalf, by + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setBudgetAmt.rect = (D2D1_RECT_F){ bx, by + 18, bx + bhalf, by + 52 };

    d2d_draw_text(ctx, L"SAVINGS GOAL (OPT.)", (D2D1_RECT_F){ bx + bhalf + 10, by, bx + bw, by + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setSavings.rect = (D2D1_RECT_F){ bx + bhalf + 10, by + 18, bx + bw, by + 52 };

    d2d_draw_text(ctx, L"ACTIVE MONTH (YYYY-MM)", (D2D1_RECT_F){ bx, by + stp, bx + bw, by + stp + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setMonth.rect = (D2D1_RECT_F){ bx, by + stp + 18, bx + bw, by + stp + 52 };

    d2d_draw_text(ctx, L"CURRENT DAY (DIVIDES REMAINING DAYS)", (D2D1_RECT_F){ bx, by + 2 * stp, bx + bw, by + 2 * stp + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.btnDayMinus.rect = (D2D1_RECT_F){ bx, by + 2 * stp + 18, bx + 42, by + 2 * stp + 52 };
    g_app.setDay.rect      = (D2D1_RECT_F){ bx + 50, by + 2 * stp + 18, bx + bw - 50, by + 2 * stp + 52 };
    g_app.btnDayPlus.rect  = (D2D1_RECT_F){ bx + bw - 42, by + 2 * stp + 18, bx + bw, by + 2 * stp + 52 };

    d2d_draw_text(ctx, L"CAUTION ALERT THRESHOLD (%)", (D2D1_RECT_F){ bx, by + 3 * stp, bx + bw, by + 3 * stp + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    g_app.setThresh.rect = (D2D1_RECT_F){ bx, by + 3 * stp + 18, bx + bw, by + 3 * stp + 52 };

    g_app.btnSaveBudget.rect = (D2D1_RECT_F){ bx, by + 4 * stp + 12, bx + bw, by + 4 * stp + 50 };
    g_app.btnLoadDemo.rect   = (D2D1_RECT_F){ bx, budCard.bottom - 56, bx + (bw - 10) * 0.5f, budCard.bottom - 18 };
    g_app.btnResetAll.rect   = (D2D1_RECT_F){ bx + (bw - 10) * 0.5f + 10, budCard.bottom - 56, bx + bw, budCard.bottom - 18 };

    d2d_draw_glass_input(ctx, &g_app.setBudgetAmt, th, g_app.nowMs);
    d2d_draw_glass_input(ctx, &g_app.setSavings, th, g_app.nowMs);
    d2d_draw_glass_input(ctx, &g_app.setMonth, th, g_app.nowMs);
    d2d_draw_glass_button(ctx, &g_app.btnDayMinus, th);
    d2d_draw_glass_input(ctx, &g_app.setDay, th, g_app.nowMs);
    d2d_draw_glass_button(ctx, &g_app.btnDayPlus, th);
    d2d_draw_glass_input(ctx, &g_app.setThresh, th, g_app.nowMs);
    d2d_draw_glass_button(ctx, &g_app.btnSaveBudget, th);
    d2d_draw_glass_button(ctx, &g_app.btnLoadDemo, th);
    d2d_draw_glass_button(ctx, &g_app.btnResetAll, th);

    d2d_draw_glass_dropdown(ctx, &g_app.setCountry, th, 1);
}

static void render_modal(D2DContext *ctx) {
    if (g_app.modal == MODAL_NONE && g_app.modalAnim <= 0.02f) return;
    int th = active_theme();
    FLOAT t = ui_ease_out(g_app.modalAnim);

    D2D1_RECT_F full = { 0, 0, ctx->width, ctx->height };
    D2D1_COLOR_F dim = ui_rgba(15, 23, 42, 0.34f * t);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &dim);
    (ctx->rt)->lpVtbl->Base.FillRectangle((ID2D1RenderTarget *)ctx->rt, &full, (ID2D1Brush *)ctx->solidBrush);

    if (g_app.modal == MODAL_ALLOWANCE) {
        FLOAT mw = 472.0f, mh = 358.0f;
        FLOAT mx = (ctx->width - mw) * 0.5f;
        FLOAT my = (ctx->height - mh) * 0.5f + (1.0f - t) * 24.0f;
        D2D1_RECT_F mr = { mx, my, mx + mw, my + mh };
        d2d_draw_glass_panel(ctx, mr, 24.0f, 0.90f, ui_theme_primary(th, 1.0f), 0.25f);

        char mTitle[32];
        sw_format_month_title(g_app.store.budget.active_month, mTitle, sizeof(mTitle));
        wchar_t wmTitle[32], wHead[64], wSub[140], wSym[12];
        to_wide(mTitle, wmTitle, 32);
        to_wide(g_app.store.profile.currency_symbol, wSym, 12);
        swprintf(wHead, 64, L"%ls Allowance", wmTitle);
        swprintf(wSub, 140,
                 L"Day %d of %d (%d remaining days). Optionally set a savings goal to protect before dividing.",
                 g_app.analytics.current_day, g_app.analytics.days_in_month, g_app.analytics.days_remaining);

        d2d_draw_text(ctx, wHead, (D2D1_RECT_F){ mx + 24, my + 18, mx + mw - 24, my + 46 },
                      ctx->fTitle, ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_text(ctx, wSub, (D2D1_RECT_F){ mx + 24, my + 48, mx + mw - 24, my + 90 },
                      ctx->fSmall, ui_rgba(71, 85, 105, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_hairline(ctx, mx + 24, my + 94, mx + mw - 24, my + 94, 0.07f);

        wchar_t wLbl[48], wSavLbl[56];
        swprintf(wLbl, 48, L"MONTHLY ALLOWANCE (%ls)", wSym);
        swprintf(wSavLbl, 56, L"MONTHLY SAVINGS RESERVE (%ls, OPTIONAL)", wSym);

        d2d_draw_text(ctx, wLbl, (D2D1_RECT_F){ mx + 24, my + 104, mx + mw - 24, my + 122 },
                      ctx->fLabel, ui_rgba(100, 116, 139, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        g_app.alwAmt.rect = (D2D1_RECT_F){ mx + 24, my + 124, mx + mw - 24, my + 162 };
        d2d_draw_glass_input(ctx, &g_app.alwAmt, th, g_app.nowMs);

        d2d_draw_text(ctx, wSavLbl, (D2D1_RECT_F){ mx + 24, my + 172, mx + mw - 24, my + 190 },
                      ctx->fLabel, ui_rgba(100, 116, 139, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        g_app.alwSavings.rect = (D2D1_RECT_F){ mx + 24, my + 192, mx + mw - 24, my + 230 };
        d2d_draw_glass_input(ctx, &g_app.alwSavings, th, g_app.nowMs);

        /* Live Safe Daily Limit Preview */
        char aTmp[32], sTmp[32];
        ui_input_get_utf8(&g_app.alwAmt, aTmp, sizeof(aTmp));
        ui_input_get_utf8(&g_app.alwSavings, sTmp, sizeof(sTmp));
        float pBud = strtof(aTmp, NULL);
        float pSav = strtof(sTmp, NULL);
        if (pSav < 0.0f) pSav = 0.0f;
        if (pSav > pBud) pSav = pBud;
        float pRem = (pBud - pSav) - g_app.analytics.total_spent;
        float pDaily = (pBud > 0.0f && pRem > 0.0f && g_app.analytics.days_remaining > 0)
                       ? (pRem / (float)g_app.analytics.days_remaining) : 0.0f;
        wchar_t wPrev[96], wPrevNum[32];
        format_money_w(pDaily, wPrevNum, 32, 0);
        if (g_app.modalError[0] != L'\0') {
            d2d_draw_text(ctx, g_app.modalError, (D2D1_RECT_F){ mx + 24, my + 240, mx + mw - 24, my + 264 },
                          ctx->fSmall, ui_rgba(185, 28, 28, 1.0f),
                          DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        } else {
            swprintf(wPrev, 96, L"Live Safe Daily Limit: %ls / day across %d remaining days",
                     wPrevNum, g_app.analytics.days_remaining);
            d2d_draw_text(ctx, wPrev, (D2D1_RECT_F){ mx + 24, my + 240, mx + mw - 24, my + 264 },
                          ctx->fBodyBold, ui_theme_primary(th, 1.0f),
                          DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        FLOAT bY = my + mh - 60.0f;
        g_app.btnAlwCancel.rect = (D2D1_RECT_F){ mx + mw - 294, bY, mx + mw - 204, bY + 40 };
        g_app.btnAlwSave.rect   = (D2D1_RECT_F){ mx + mw - 194, bY, mx + mw - 24,  bY + 40 };
        d2d_draw_glass_button(ctx, &g_app.btnAlwCancel, th);
        d2d_draw_glass_button(ctx, &g_app.btnAlwSave, th);
    } else if (g_app.modal == MODAL_EXPENSE) {
        FLOAT mw = 516.0f, mh = 486.0f;
        FLOAT mx = (ctx->width - mw) * 0.5f;
        FLOAT my = (ctx->height - mh) * 0.5f + (1.0f - t) * 24.0f;
        D2D1_RECT_F mr = { mx, my, mx + mw, my + mh };
        d2d_draw_glass_panel(ctx, mr, 24.0f, 0.90f, ui_theme_primary(th, 1.0f), 0.25f);

        d2d_draw_text(ctx, g_app.expEditId > 0 ? L"Edit Transaction" : L"Record New Expense",
                      (D2D1_RECT_F){ mx + 24, my + 16, mx + mw - 24, my + 44 },
                      ctx->fTitle, ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_hairline(ctx, mx + 24, my + 48, mx + mw - 24, my + 48, 0.07f);

        d2d_draw_text(ctx, L"CATEGORY", (D2D1_RECT_F){ mx + 24, my + 56, mx + mw - 24, my + 74 },
                      ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        for (int i = 0; i < MAX_CATEGORIES; i++) {
            int col = i % 4, row = i / 4;
            FLOAT cw = 112.0f, ch = 34.0f;
            FLOAT cx = mx + 24.0f + col * (cw + 7.0f);
            FLOAT cy = my + 78.0f + row * (ch + 8.0f);
            D2D1_RECT_F cr = { cx, cy, cx + cw, cy + ch };
            g_app.expCatRects[i] = cr;
            int sel = (i == g_app.expCatIdx);
            D2D1_COLOR_F cc = ui_cat_color(SPENDWISE_CATEGORIES[i], 1.0f);
            D2D1_ROUNDED_RECT crr = { cr, 10.0f, 10.0f };
            D2D1_COLOR_F bg = sel ? ui_cat_color(SPENDWISE_CATEGORIES[i], 0.14f) : ui_rgba(255, 255, 255, 0.56f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bg);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &crr, (ID2D1Brush *)ctx->solidBrush);
            D2D1_COLOR_F bd = sel ? cc : ui_rgba(15, 23, 42, 0.10f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bd);
            (ctx->rt)->lpVtbl->Base.DrawRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &crr, (ID2D1Brush *)ctx->solidBrush, sel ? 1.5f : 1.0f, NULL);

            d2d_draw_cat_icon(ctx, SPENDWISE_CATEGORIES[i], cx + 16.0f, cy + ch * 0.5f, 13.0f, cc);
            wchar_t wC[24];
            to_wide(SPENDWISE_CATEGORIES[i], wC, 24);
            d2d_draw_text(ctx, wC, (D2D1_RECT_F){ cx + 28, cy, cx + cw - 4, cy + ch },
                          ctx->fSmall, ui_rgba(15, 23, 42, 0.94f),
                          DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        FLOAT fy = my + 166.0f;
        FLOAT half = (mw - 60.0f) * 0.5f;
        wchar_t wAmtLbl[32], wSym[12];
        to_wide(g_app.store.profile.currency_symbol, wSym, 12);
        swprintf(wAmtLbl, 32, L"AMOUNT (%ls)", wSym);

        d2d_draw_text(ctx, wAmtLbl, (D2D1_RECT_F){ mx + 24, fy, mx + 24 + half, fy + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        g_app.expAmt.rect = (D2D1_RECT_F){ mx + 24, fy + 20, mx + 24 + half, fy + 58 };

        d2d_draw_text(ctx, L"DATE (AUTO-FETCHED)", (D2D1_RECT_F){ mx + 36 + half, fy, mx + mw - 24, fy + 16 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        g_app.expDate.rect = (D2D1_RECT_F){ mx + 36 + half, fy + 20, mx + mw - 24, fy + 58 };

        /* Quick Amount Chips */
        const char *ccode = g_app.store.profile.currency_code;
        int highScale = (_stricmp(ccode, "INR") == 0 || _stricmp(ccode, "JPY") == 0 || _stricmp(ccode, "PKR") == 0);
        const int presets[4] = { highScale ? 50 : 5, highScale ? 100 : 10, highScale ? 250 : 25, highScale ? 500 : 50 };
        FLOAT pyChip = fy + 66.0f;
        FLOAT chipW = (mw - 48.0f - 24.0f) * 0.25f;
        for (int p = 0; p < 4; p++) {
            FLOAT px0 = mx + 24.0f + p * (chipW + 8.0f);
            D2D1_RECT_F pr = { px0, pyChip, px0 + chipW, pyChip + 26.0f };
            g_app.expPresetRects[p] = pr;
            D2D1_ROUNDED_RECT prr = { pr, 8.0f, 8.0f };
            D2D1_COLOR_F pbg = ui_theme_primary(th, 0.08f);
            D2D1_COLOR_F pbd = ui_theme_primary(th, 0.24f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &pbg);
            (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &prr, (ID2D1Brush *)ctx->solidBrush);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &pbd);
            (ctx->rt)->lpVtbl->Base.DrawRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &prr, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);
            wchar_t wP[24];
            swprintf(wP, 24, L"+%ls%ls%d", wSym, (wcslen(wSym) > 1 ? L" " : L""), presets[p]);
            d2d_draw_text(ctx, wP, pr, ctx->fSmall, ui_theme_primary(th, 1.0f), DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        d2d_draw_text(ctx, L"DESCRIPTION", (D2D1_RECT_F){ mx + 24, fy + 106, mx + mw - 24, fy + 122 }, ctx->fLabel, ui_rgba(100, 116, 139, 1.0f), DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        g_app.expDesc.rect = (D2D1_RECT_F){ mx + 24, fy + 126, mx + mw - 24, fy + 164 };

        d2d_draw_glass_input(ctx, &g_app.expAmt, th, g_app.nowMs);
        d2d_draw_glass_input(ctx, &g_app.expDate, th, g_app.nowMs);
        d2d_draw_glass_input(ctx, &g_app.expDesc, th, g_app.nowMs);

        if (g_app.modalError[0] != L'\0') {
            d2d_draw_text(ctx, g_app.modalError,
                          (D2D1_RECT_F){ mx + 24, my + mh - 94, mx + mw - 24, my + mh - 70 },
                          ctx->fSmall, ui_rgba(185, 28, 28, 1.0f),
                          DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }

        FLOAT bY = my + mh - 60.0f;
        g_app.btnExpDelete.rect = (D2D1_RECT_F){ mx + 24, bY, mx + 114, bY + 38 };
        g_app.btnExpCancel.rect = (D2D1_RECT_F){ mx + mw - 246, bY, mx + mw - 158, bY + 38 };
        g_app.btnExpSave.rect   = (D2D1_RECT_F){ mx + mw - 148, bY, mx + mw - 24, bY + 38 };
        d2d_draw_glass_button(ctx, &g_app.btnExpDelete, th);
        d2d_draw_glass_button(ctx, &g_app.btnExpCancel, th);
        d2d_draw_glass_button(ctx, &g_app.btnExpSave, th);
    } else if (g_app.modal == MODAL_REPORT) {
        FLOAT mw = 656.0f, mh = 532.0f;
        FLOAT mx = (ctx->width - mw) * 0.5f;
        FLOAT my = (ctx->height - mh) * 0.5f + (1.0f - t) * 24.0f;
        D2D1_RECT_F mr = { mx, my, mx + mw, my + mh };
        d2d_draw_glass_panel(ctx, mr, 24.0f, 0.92f, ui_rgba(5, 150, 105, 1.0f), 0.22f);

        d2d_draw_text(ctx, L"Monthly Summary Report",
                      (D2D1_RECT_F){ mx + 24, my + 16, mx + mw - 24, my + 44 },
                      ctx->fTitle, ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        D2D1_RECT_F txtR = { mx + 22, my + 54, mx + mw - 22, my + mh - 70 };
        D2D1_ROUNDED_RECT bgR = { txtR, 12.0f, 12.0f };
        D2D1_COLOR_F tbg = ui_rgba(241, 245, 249, 0.85f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &tbg);
        (ctx->rt)->lpVtbl->Base.FillRoundedRectangle((ID2D1RenderTarget *)ctx->rt, &bgR, (ID2D1Brush *)ctx->solidBrush);

        (ctx->rt)->lpVtbl->Base.PushAxisAlignedClip((ID2D1RenderTarget *)ctx->rt, &txtR, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
        IDWriteTextFormat_SetWordWrapping(ctx->fMono, DWRITE_WORD_WRAPPING_WRAP);
        D2D1_RECT_F scR = { txtR.left + 16, txtR.top + 12 - g_app.repScrollY, txtR.right - 16, txtR.top + 3000.0f };
        d2d_draw_text(ctx, g_app.reportText, scR, ctx->fMono, ui_rgba(15, 23, 42, 0.95f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
        (ctx->rt)->lpVtbl->Base.PopAxisAlignedClip((ID2D1RenderTarget *)ctx->rt);

        FLOAT bY = my + mh - 56.0f;
        g_app.btnRepExport.rect = (D2D1_RECT_F){ mx + 22,  bY, mx + 194, bY + 38 };
        g_app.btnRepCsv.rect    = (D2D1_RECT_F){ mx + 206, bY, mx + 368, bY + 38 };
        g_app.btnRepClose.rect  = (D2D1_RECT_F){ mx + mw - 116, bY, mx + mw - 22, bY + 38 };
        d2d_draw_glass_button(ctx, &g_app.btnRepExport, th);
        d2d_draw_glass_button(ctx, &g_app.btnRepCsv, th);
        d2d_draw_glass_button(ctx, &g_app.btnRepClose, th);
    }
}

static void render_frame(void) {
    if (!g_app.d2d.rt) return;
    int th = active_theme();

    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)g_app.d2d.rt;
    (rt)->lpVtbl->BeginDraw(rt);

    d2d_draw_aurora(&g_app.d2d, g_app.timeSec, th);

    if (!g_app.store.profile.is_configured) {
        render_onboarding(&g_app.d2d);
    } else {
        FLOAT sideW = 236.0f;
        render_sidebar(&g_app.d2d, sideW);

        FLOAT wx = 16.0f + sideW + 18.0f;
        FLOAT ww = g_app.d2d.width - wx - 18.0f;
        wchar_t wFirst[32], wGreet[80];
        to_wide(g_app.store.profile.first_name, wFirst, 32);
        swprintf(wGreet, 80, L"Welcome back, %ls", wFirst[0] ? wFirst : L"there");

        d2d_draw_text(&g_app.d2d, wGreet,
                      (D2D1_RECT_F){ wx, 14.0f, wx + ww - 480.0f, 39.0f },
                      g_app.d2d.fTitle, ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        d2d_draw_text(&g_app.d2d, L"Ctrl+N New Expense  \x2022  Ctrl+B Allowance  \x2022  Ctrl+F Search",
                      (D2D1_RECT_F){ wx, 39.0f, wx + ww - 480.0f, 56.0f },
                      g_app.d2d.fSmall, ui_rgba(100, 116, 139, 0.85f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        char mTitle[32];
        sw_format_month_title(g_app.store.budget.active_month, mTitle, sizeof(mTitle));
        wchar_t wmTitle[32], wMPill[64];
        to_wide(mTitle, wmTitle, 32);
        swprintf(wMPill, 64, L"%ls  \x2022  Day %d/%d",
                 wmTitle, g_app.analytics.current_day, g_app.analytics.days_in_month);

        D2D1_RECT_F mpR = { g_app.d2d.width - 498.0f, 20.0f, g_app.d2d.width - 294.0f, 52.0f };
        d2d_draw_glass_panel(&g_app.d2d, mpR, 16.0f, 0.56f, ui_rgba(255, 255, 255, 1.0f), 0.10f);
        d2d_draw_text(&g_app.d2d, wMPill, mpR, g_app.d2d.fSmall, ui_rgba(15, 23, 42, 0.90f),
                      DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        g_app.btnHeaderAllowance.rect = (D2D1_RECT_F){ g_app.d2d.width - 282.0f, 20.0f, g_app.d2d.width - 156.0f, 52.0f };
        g_app.btnExportQuick.rect     = (D2D1_RECT_F){ g_app.d2d.width - 144.0f, 20.0f, g_app.d2d.width - 18.0f,  52.0f };
        d2d_draw_glass_button(&g_app.d2d, &g_app.btnHeaderAllowance, th);
        d2d_draw_glass_button(&g_app.d2d, &g_app.btnExportQuick, th);

        FLOAT slideOffset = (1.0f - ui_ease_out(g_app.pageAnim)) * 18.0f;
        D2D1_RECT_F contentArea = { wx, 66.0f + slideOffset, g_app.d2d.width - 18.0f, g_app.d2d.height - 18.0f + slideOffset };

        switch (g_app.page) {
            case PAGE_OVERVIEW:     render_overview_page(&g_app.d2d, contentArea); break;
            case PAGE_TRANSACTIONS: render_transactions_page(&g_app.d2d, contentArea); break;
            case PAGE_ANALYTICS:    render_analytics_page(&g_app.d2d, contentArea); break;
            case PAGE_SETTINGS:     render_settings_page(&g_app.d2d, contentArea); break;
        }
    }

    render_modal(&g_app.d2d);

    if (g_app.toastAnim > 0.02f && g_app.toastText[0]) {
        FLOAT tw = 360.0f, thh = 40.0f;
        FLOAT tx = (g_app.d2d.width - tw) * 0.5f;
        FLOAT ty = g_app.d2d.height - 58.0f + (1.0f - g_app.toastAnim) * 20.0f;
        D2D1_RECT_F tr = { tx, ty, tx + tw, ty + thh };
        d2d_draw_glass_panel(&g_app.d2d, tr, 20.0f, 0.90f, ui_theme_primary(th, 1.0f), 0.35f);
        d2d_draw_text(&g_app.d2d, g_app.toastText, tr, g_app.d2d.fBodyBold,
                      ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    HRESULT hr = (rt)->lpVtbl->EndDraw(rt, NULL, NULL);
    if (hr == (HRESULT)D2DERR_RECREATE_TARGET) {
        d2d_recreate(&g_app.d2d, g_app.hwnd);
    }
}

/* ==================== 60 FPS Animation Step ==================== */

static void tick_animations(void) {
    g_app.nowMs = GetTickCount64();
    g_app.timeSec = (FLOAT)(g_app.nowMs - g_app.startMs) / 1000.0f;

    g_app.pageAnim  = ui_clamp(g_app.pageAnim + 0.08f, 0.0f, 1.0f);
    g_app.chartAnim = ui_clamp(g_app.chartAnim + 0.045f, 0.0f, 1.0f);

    FLOAT targetNavY = 16.0f + 146.0f + (FLOAT)g_app.page * 48.0f;
    if (g_app.navAnimY < 10.0f) g_app.navAnimY = targetNavY;
    g_app.navAnimY = ui_lerp(g_app.navAnimY, targetNavY, 0.24f);

    g_app.modalAnim = ui_lerp(g_app.modalAnim, (g_app.modal != MODAL_NONE) ? 1.0f : 0.0f, 0.25f);
    g_app.toastAnim = ui_lerp(g_app.toastAnim, (g_app.nowMs < g_app.toastExpireMs) ? 1.0f : 0.0f, 0.20f);

    g_app.animBudget = ui_lerp(g_app.animBudget, g_app.analytics.monthly_budget, 0.18f);
    g_app.animSpent  = ui_lerp(g_app.animSpent,  g_app.analytics.total_spent,    0.18f);
    g_app.animRem    = ui_lerp(g_app.animRem,    g_app.analytics.remaining_balance, 0.18f);
    g_app.animSafe   = ui_lerp(g_app.animSafe,   g_app.analytics.safe_daily_limit,  0.18f);

    g_app.txScrollY = ui_lerp(g_app.txScrollY, g_app.txTargetScrollY, 0.26f);

    GlassInput *inputs[] = {
        &g_app.obFirstName, &g_app.obLastName, &g_app.obEmail, &g_app.obPhone,
        &g_app.txSearch, &g_app.setFirstName, &g_app.setLastName, &g_app.setEmail,
        &g_app.setPhone, &g_app.setBudgetAmt, &g_app.setSavings, &g_app.setMonth,
        &g_app.setDay, &g_app.setThresh, &g_app.expAmt, &g_app.expDate,
        &g_app.expDesc, &g_app.alwAmt, &g_app.alwSavings
    };
    for (int i = 0; i < (int)(sizeof(inputs) / sizeof(inputs[0])); i++) {
        int hov = ui_pt_in_rect(g_app.mouseX, g_app.mouseY, inputs[i]->rect);
        inputs[i]->hoverAnim = ui_lerp(inputs[i]->hoverAnim, hov ? 1.0f : 0.0f, 0.22f);
        inputs[i]->focusAnim = ui_lerp(inputs[i]->focusAnim, inputs[i]->focused ? 1.0f : 0.0f, 0.24f);
    }

    GlassButton *btns[] = {
        &g_app.obStartBtn, &g_app.btnSideAdd, &g_app.btnHeroAllowance,
        &g_app.btnHeaderAllowance, &g_app.btnExportQuick, &g_app.btnEmptyAdd,
        &g_app.btnAnExport, &g_app.btnAnCsv, &g_app.btnSaveProfile, &g_app.btnSaveBudget,
        &g_app.btnDayMinus, &g_app.btnDayPlus, &g_app.btnLoadDemo, &g_app.btnResetAll,
        &g_app.btnExpSave, &g_app.btnExpCancel, &g_app.btnExpDelete,
        &g_app.btnAlwSave, &g_app.btnAlwCancel,
        &g_app.btnRepExport, &g_app.btnRepCsv, &g_app.btnRepClose
    };
    for (int i = 0; i < (int)(sizeof(btns) / sizeof(btns[0])); i++) {
        int hov = btns[i]->visible && ui_pt_in_rect(g_app.mouseX, g_app.mouseY, btns[i]->rect);
        btns[i]->hoverAnim = ui_lerp(btns[i]->hoverAnim, hov ? 1.0f : 0.0f, 0.22f);
        btns[i]->pressAnim = ui_lerp(btns[i]->pressAnim, (hov && g_app.mouseDown) ? 1.0f : 0.0f, 0.30f);
    }

    GlassDropdown *dds[] = {
        &g_app.obCountry, &g_app.txCatDD, &g_app.txMonthDD,
        &g_app.txSortDD, &g_app.setCountry
    };
    for (int i = 0; i < (int)(sizeof(dds) / sizeof(dds[0])); i++) {
        int hov = ui_pt_in_rect(g_app.mouseX, g_app.mouseY, dds[i]->rect);
        dds[i]->hoverAnim = ui_lerp(dds[i]->hoverAnim, hov ? 1.0f : 0.0f, 0.22f);
        dds[i]->openAnim  = ui_lerp(dds[i]->openAnim, dds[i]->open ? 1.0f : 0.0f, 0.26f);
    }
}

/* ==================== Input & Click Dispatch ==================== */

static void clear_all_focus(void) {
    GlassInput *inputs[] = {
        &g_app.obFirstName, &g_app.obLastName, &g_app.obEmail, &g_app.obPhone,
        &g_app.txSearch, &g_app.setFirstName, &g_app.setLastName, &g_app.setEmail,
        &g_app.setPhone, &g_app.setBudgetAmt, &g_app.setSavings, &g_app.setMonth,
        &g_app.setDay, &g_app.setThresh, &g_app.expAmt, &g_app.expDate,
        &g_app.expDesc, &g_app.alwAmt, &g_app.alwSavings
    };
    for (int i = 0; i < (int)(sizeof(inputs) / sizeof(inputs[0])); i++) {
        inputs[i]->focused = 0;
        inputs[i]->selAll = 0;
    }
}

static GlassInput *get_focused_input(void) {
    GlassInput *inputs[] = {
        &g_app.obFirstName, &g_app.obLastName, &g_app.obEmail, &g_app.obPhone,
        &g_app.txSearch, &g_app.setFirstName, &g_app.setLastName, &g_app.setEmail,
        &g_app.setPhone, &g_app.setBudgetAmt, &g_app.setSavings, &g_app.setMonth,
        &g_app.setDay, &g_app.setThresh, &g_app.expAmt, &g_app.expDate,
        &g_app.expDesc, &g_app.alwAmt, &g_app.alwSavings
    };
    for (int i = 0; i < (int)(sizeof(inputs) / sizeof(inputs[0])); i++) {
        if (inputs[i]->focused) return inputs[i];
    }
    return NULL;
}

static int handle_dropdown_click(GlassDropdown *dd, FLOAT x, FLOAT y) {
    if (dd->open) {
        D2D1_RECT_F mr = ui_dropdown_menu_rect(dd);
        if (ui_pt_in_rect(x, y, mr)) {
            int startIdx = 0;
            if (dd->count > 7 && dd->selected >= 5) {
                startIdx = dd->selected - 3;
                if (startIdx > dd->count - 7) startIdx = dd->count - 7;
            }
            int idx = startIdx + (int)((y - mr.top - 5.0f) / 30.0f);
            if (idx >= 0 && idx < dd->count) {
                dd->selected = idx;
                dd->open = 0;
                return 2;
            }
        }
        dd->open = 0;
        return 1;
    }
    if (ui_pt_in_rect(x, y, dd->rect)) {
        dd->open = 1;
        return 1;
    }
    return 0;
}

static void save_allowance_from_modal(void) {
    char amtS[32], savS[32];
    ui_input_get_utf8(&g_app.alwAmt, amtS, sizeof(amtS));
    ui_input_get_utf8(&g_app.alwSavings, savS, sizeof(savS));
    float amt = strtof(amtS, NULL);
    float sav = (savS[0] != '\0') ? strtof(savS, NULL) : 0.0f;
    if (amt <= 0.0f) {
        wcscpy(g_app.modalError, L"Please enter a valid allowance greater than 0.");
        return;
    }
    if (sav < 0.0f) sav = 0.0f;
    if (sav >= amt) {
        wcscpy(g_app.modalError, L"Savings goal must be less than monthly allowance.");
        return;
    }
    sw_set_monthly_allowance_with_goal(&g_app.store, amt, sav);
    sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
    g_app.modal = MODAL_NONE;
    sync_settings_from_store();
    refresh_data(1);
    show_toast(sav > 0.0f ? L"Allowance & savings goal updated!" : L"Monthly allowance updated!");
}

static void save_expense_from_modal(void) {
    char amtS[32], dateS[16], descS[64];
    ui_input_get_utf8(&g_app.expAmt, amtS, sizeof(amtS));
    ui_input_get_utf8(&g_app.expDate, dateS, sizeof(dateS));
    ui_input_get_utf8(&g_app.expDesc, descS, sizeof(descS));

    float amt = strtof(amtS, NULL);
    if (amt <= 0.0f) {
        wcscpy(g_app.modalError, L"Please enter an amount greater than 0.");
        return;
    }
    if (!sw_is_valid_date(dateS)) {
        wcscpy(g_app.modalError, L"Date must be valid YYYY-MM-DD.");
        return;
    }
    const char *cat = SPENDWISE_CATEGORIES[g_app.expCatIdx];
    int ok = (g_app.expEditId > 0)
        ? sw_edit_expense(&g_app.store, g_app.expEditId, dateS, cat, descS, amt)
        : sw_add_expense(&g_app.store, dateS, cat, descS, amt, NULL);

    if (!ok) {
        wcscpy(g_app.modalError, L"Unable to save transaction.");
        return;
    }
    sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
    g_app.modal = MODAL_NONE;
    refresh_data(1);
    show_toast(g_app.expEditId > 0 ? L"Transaction updated" : L"Expense recorded");
}

static void handle_mouse_move(FLOAT x, FLOAT y) {
    g_app.mouseX = x;
    g_app.mouseY = y;

    if (g_app.modal != MODAL_NONE) return;

    if (!g_app.store.profile.is_configured) {
        if (g_app.obCountry.open) {
            D2D1_RECT_F mr = ui_dropdown_menu_rect(&g_app.obCountry);
            int st = (g_app.obCountry.count > 7 && g_app.obCountry.selected >= 5)
                ? ((g_app.obCountry.selected - 3 > g_app.obCountry.count - 7) ? g_app.obCountry.count - 7 : g_app.obCountry.selected - 3)
                : 0;
            g_app.obCountry.hoverIdx = ui_pt_in_rect(x, y, mr) ? (st + (int)((y - mr.top - 5.0f) / 30.0f)) : -1;
        }
        return;
    }

    g_app.hoverNav = -1;
    for (int i = 0; i < 4; i++) {
        if (ui_pt_in_rect(x, y, g_app.navRects[i])) g_app.hoverNav = i;
    }

    if (g_app.page == PAGE_OVERVIEW) {
        g_app.hoverSlice = -1;
        FLOAT botTop = 66.0f + 216.0f + 16.0f;
        FLOAT botH = (g_app.d2d.height - 18.0f) - botTop;
        FLOAT dR = ui_clamp((botH - 84.0f) * 0.42f, 54.0f, 82.0f);
        FLOAT cx = (16.0f + 236.0f + 18.0f) + 28.0f + dR;
        FLOAT cy = botTop + 54.0f + dR;
        FLOAT dx = x - cx, dy = y - cy;
        FLOAT dist = sqrtf(dx * dx + dy * dy);
        if (dist >= dR * 0.60f && dist <= dR + 6.0f && g_app.analytics.total_spent > 0.0f) {
            FLOAT deg = atan2f(dy, dx) * (FLOAT)(180.0 / 3.14159265358979323846) + 90.0f;
            if (deg < 0.0f) deg += 360.0f;
            FLOAT acc = 0.0f;
            for (int i = 0; i < g_app.analytics.category_count; i++) {
                FLOAT sw = (g_app.analytics.categories[i].percentage / 100.0f) * 360.0f;
                if (deg >= acc && deg <= acc + sw) { g_app.hoverSlice = i; break; }
                acc += sw;
            }
        }
    } else if (g_app.page == PAGE_TRANSACTIONS) {
        GlassDropdown *dds[3] = { &g_app.txCatDD, &g_app.txMonthDD, &g_app.txSortDD };
        for (int k = 0; k < 3; k++) {
            if (dds[k]->open) {
                D2D1_RECT_F mr = ui_dropdown_menu_rect(dds[k]);
                dds[k]->hoverIdx = ui_pt_in_rect(x, y, mr) ? (int)((y - mr.top - 5.0f) / 30.0f) : -1;
            }
        }
        g_app.hoverTxRow = -1;
        g_app.hoverTxAction = 0;
        FLOAT wx = 16.0f + 236.0f + 18.0f;
        D2D1_RECT_F viewR = { wx + 12, 66.0f + 76.0f + 46.0f, g_app.d2d.width - 30.0f, g_app.d2d.height - 32.0f };
        if (ui_pt_in_rect(x, y, viewR)) {
            int row = (int)((y - viewR.top + g_app.txScrollY) / 54.0f);
            if (row >= 0 && row < g_app.visibleCount) {
                g_app.hoverTxRow = row;
                FLOAT rightEdge = viewR.right - 14.0f;
                if (x >= rightEdge - 96 && x <= rightEdge - 52) g_app.hoverTxAction = 1;
                else if (x >= rightEdge - 46 && x <= rightEdge - 8) g_app.hoverTxAction = 2;
            }
        }
    } else if (g_app.page == PAGE_SETTINGS && g_app.setCountry.open) {
        D2D1_RECT_F mr = ui_dropdown_menu_rect(&g_app.setCountry);
        int st = (g_app.setCountry.count > 7 && g_app.setCountry.selected >= 5)
            ? ((g_app.setCountry.selected - 3 > g_app.setCountry.count - 7) ? g_app.setCountry.count - 7 : g_app.setCountry.selected - 3)
            : 0;
        g_app.setCountry.hoverIdx = ui_pt_in_rect(x, y, mr) ? (st + (int)((y - mr.top - 5.0f) / 30.0f)) : -1;
    }
}

static void handle_mouse_click(FLOAT x, FLOAT y) {
    if (g_app.modal == MODAL_ALLOWANCE) {
        clear_all_focus();
        if (ui_pt_in_rect(x, y, g_app.alwAmt.rect))     { g_app.alwAmt.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.alwSavings.rect)) { g_app.alwSavings.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.btnAlwSave.rect)) { save_allowance_from_modal(); return; }
        if (ui_pt_in_rect(x, y, g_app.btnAlwCancel.rect)) { g_app.modal = MODAL_NONE; return; }
        return;
    }
    if (g_app.modal == MODAL_EXPENSE) {
        clear_all_focus();
        if (ui_pt_in_rect(x, y, g_app.expAmt.rect))  { g_app.expAmt.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.expDate.rect)) { g_app.expDate.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.expDesc.rect)) { g_app.expDesc.focused = 1; return; }
        for (int p = 0; p < 4; p++) {
            if (ui_pt_in_rect(x, y, g_app.expPresetRects[p])) {
                const char *ccode = g_app.store.profile.currency_code;
                int highScale = (_stricmp(ccode, "INR") == 0 || _stricmp(ccode, "JPY") == 0 || _stricmp(ccode, "PKR") == 0);
                const int presets[4] = { highScale ? 50 : 5, highScale ? 100 : 10, highScale ? 250 : 25, highScale ? 500 : 50 };
                char curS[32], nextS[32];
                ui_input_get_utf8(&g_app.expAmt, curS, sizeof(curS));
                float curV = (curS[0] != '\0') ? strtof(curS, NULL) : 0.0f;
                snprintf(nextS, sizeof(nextS), "%.0f", curV + (float)presets[p]);
                ui_input_set_utf8(&g_app.expAmt, nextS);
                g_app.expAmt.focused = 1;
                return;
            }
        }
        for (int i = 0; i < MAX_CATEGORIES; i++) {
            if (ui_pt_in_rect(x, y, g_app.expCatRects[i])) { g_app.expCatIdx = i; return; }
        }
        if (ui_pt_in_rect(x, y, g_app.btnExpSave.rect)) { save_expense_from_modal(); return; }
        if (ui_pt_in_rect(x, y, g_app.btnExpCancel.rect)) { g_app.modal = MODAL_NONE; return; }
        if (g_app.btnExpDelete.visible && ui_pt_in_rect(x, y, g_app.btnExpDelete.rect)) {
            sw_delete_expense(&g_app.store, g_app.expEditId);
            sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
            g_app.modal = MODAL_NONE;
            refresh_data(1);
            show_toast(L"Transaction deleted");
            return;
        }
        return;
    }
    if (g_app.modal == MODAL_REPORT) {
        if (ui_pt_in_rect(x, y, g_app.btnRepExport.rect)) {
            char p[128];
            snprintf(p, sizeof(p), "%s/SpendWise_Report_%s.txt", REPORTS_DIR, g_app.store.budget.active_month);
            sw_export_monthly_report(&g_app.store, &g_app.analytics, p);
            show_toast(L"Saved report to reports/ folder");
            return;
        }
        if (ui_pt_in_rect(x, y, g_app.btnRepCsv.rect)) {
            char p[128];
            snprintf(p, sizeof(p), "%s/SpendWise_Transactions_%s.csv", REPORTS_DIR, g_app.store.budget.active_month);
            sw_export_csv(&g_app.store, g_app.store.budget.active_month, p);
            show_toast(L"Exported CSV ledger to reports/ folder");
            return;
        }
        if (ui_pt_in_rect(x, y, g_app.btnRepClose.rect)) { g_app.modal = MODAL_NONE; return; }
        return;
    }

    if (!g_app.store.profile.is_configured) {
        if (g_app.obCountry.open) {
            handle_dropdown_click(&g_app.obCountry, x, y);
            return;
        }

        clear_all_focus();
        if (ui_pt_in_rect(x, y, g_app.obFirstName.rect)) { g_app.obFirstName.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.obLastName.rect))  { g_app.obLastName.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.obEmail.rect))     { g_app.obEmail.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.obPhone.rect))     { g_app.obPhone.focused = 1; return; }
        if (handle_dropdown_click(&g_app.obCountry, x, y)) return;

        for (int i = 0; i < MAX_AVATARS; i++) {
            if (ui_pt_in_rect(x, y, g_app.obAvatarRects[i])) { g_app.obAvatar = i; return; }
        }
        for (int t = 0; t < MAX_THEMES; t++) {
            if (ui_pt_in_rect(x, y, g_app.obThemeRects[t])) { g_app.obTheme = t; return; }
        }

        if (ui_pt_in_rect(x, y, g_app.obStartBtn.rect)) {
            char fn[24], ln[24], em[64], ph[24];
            ui_input_get_utf8(&g_app.obFirstName, fn, sizeof(fn));
            ui_input_get_utf8(&g_app.obLastName,  ln, sizeof(ln));
            ui_input_get_utf8(&g_app.obEmail,     em, sizeof(em));
            ui_input_get_utf8(&g_app.obPhone,     ph, sizeof(ph));

            if (fn[0] == '\0') {
                show_toast(L"Please enter your first name");
                g_app.obFirstName.focused = 1;
                return;
            }

            const CountryPreset *cp = &SPENDWISE_COUNTRIES[g_app.obCountry.selected];
            sw_init_store(&g_app.store); /* Blank store, auto-fetches today's month & day */
            sw_set_profile(&g_app.store, fn, ln, em, ph, cp->country,
                           g_app.obAvatar, g_app.obTheme);
            sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
            sync_settings_from_store();
            g_app.page = PAGE_OVERVIEW;
            refresh_data(1);
            show_toast(L"Profile created! Add your monthly allowance to begin.");
            return;
        }
        return;
    }

    if (g_app.page == PAGE_TRANSACTIONS) {
        if (g_app.txCatDD.open)   { if (handle_dropdown_click(&g_app.txCatDD, x, y) == 2) refresh_data(0); return; }
        if (g_app.txMonthDD.open) { if (handle_dropdown_click(&g_app.txMonthDD, x, y) == 2) refresh_data(0); return; }
        if (g_app.txSortDD.open)  { if (handle_dropdown_click(&g_app.txSortDD, x, y) == 2) refresh_data(0); return; }
    } else if (g_app.page == PAGE_SETTINGS && g_app.setCountry.open) {
        handle_dropdown_click(&g_app.setCountry, x, y);
        return;
    }

    clear_all_focus();

    if (ui_pt_in_rect(x, y, g_app.btnSideAdd.rect))         { open_expense_modal(0); return; }
    if (ui_pt_in_rect(x, y, g_app.btnHeaderAllowance.rect)) { open_allowance_modal(); return; }
    if (ui_pt_in_rect(x, y, g_app.btnExportQuick.rect))     { open_report_modal(); return; }
    if (ui_pt_in_rect(x, y, g_app.sideProfileRect))         { switch_page(PAGE_SETTINGS); return; }
    for (int i = 0; i < 4; i++) {
        if (ui_pt_in_rect(x, y, g_app.navRects[i])) { switch_page((AppPage)i); return; }
    }

    if (g_app.page == PAGE_OVERVIEW) {
        if (g_app.btnHeroAllowance.visible && ui_pt_in_rect(x, y, g_app.btnHeroAllowance.rect)) {
            open_allowance_modal(); return;
        }
        if (ui_pt_in_rect(x, y, g_app.overviewSeeAllRect)) { switch_page(PAGE_TRANSACTIONS); return; }
        if (g_app.btnEmptyAdd.visible && ui_pt_in_rect(x, y, g_app.btnEmptyAdd.rect)) { open_expense_modal(0); return; }
    } else if (g_app.page == PAGE_TRANSACTIONS) {
        if (ui_pt_in_rect(x, y, g_app.txSearch.rect)) { g_app.txSearch.focused = 1; return; }
        if (handle_dropdown_click(&g_app.txCatDD, x, y)) return;
        if (handle_dropdown_click(&g_app.txMonthDD, x, y)) return;
        if (handle_dropdown_click(&g_app.txSortDD, x, y)) return;

        if (g_app.hoverTxRow >= 0 && g_app.hoverTxRow < g_app.visibleCount) {
            int id = g_app.visibleItems[g_app.hoverTxRow].id;
            if (g_app.hoverTxAction == 2) {
                sw_delete_expense(&g_app.store, id);
                sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
                refresh_data(1);
                show_toast(L"Transaction deleted");
            } else {
                open_expense_modal(id);
            }
            return;
        }
    } else if (g_app.page == PAGE_ANALYTICS) {
        if (ui_pt_in_rect(x, y, g_app.btnAnExport.rect)) { open_report_modal(); return; }
        if (ui_pt_in_rect(x, y, g_app.btnAnCsv.rect)) {
            char p[128];
            snprintf(p, sizeof(p), "%s/SpendWise_Transactions_%s.csv", REPORTS_DIR, g_app.store.budget.active_month);
            sw_export_csv(&g_app.store, g_app.store.budget.active_month, p);
            show_toast(L"Exported CSV ledger to reports/ folder");
            return;
        }
    } else if (g_app.page == PAGE_SETTINGS) {
        if (ui_pt_in_rect(x, y, g_app.setFirstName.rect)) { g_app.setFirstName.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.setLastName.rect))  { g_app.setLastName.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.setEmail.rect))     { g_app.setEmail.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.setPhone.rect))     { g_app.setPhone.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.setBudgetAmt.rect)) { g_app.setBudgetAmt.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.setSavings.rect))   { g_app.setSavings.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.setMonth.rect))     { g_app.setMonth.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.setDay.rect))       { g_app.setDay.focused = 1; return; }
        if (ui_pt_in_rect(x, y, g_app.setThresh.rect))    { g_app.setThresh.focused = 1; return; }
        if (handle_dropdown_click(&g_app.setCountry, x, y)) return;

        for (int i = 0; i < MAX_AVATARS; i++) {
            if (ui_pt_in_rect(x, y, g_app.setAvatarRects[i])) { g_app.setAvatar = i; return; }
        }
        for (int t = 0; t < MAX_THEMES; t++) {
            if (ui_pt_in_rect(x, y, g_app.setThemeRects[t])) { g_app.setTheme = t; return; }
        }

        if (ui_pt_in_rect(x, y, g_app.btnDayMinus.rect) || ui_pt_in_rect(x, y, g_app.btnDayPlus.rect)) {
            int delta = ui_pt_in_rect(x, y, g_app.btnDayPlus.rect) ? 1 : -1;
            char dS[16], mS[16];
            ui_input_get_utf8(&g_app.setDay, dS, sizeof(dS));
            ui_input_get_utf8(&g_app.setMonth, mS, sizeof(mS));
            int dim = sw_is_valid_month(mS) ? sw_days_in_month_str(mS) : 30;
            int day = atoi(dS) + delta;
            if (day < 1) day = 1;
            if (day > dim) day = dim;
            snprintf(dS, sizeof(dS), "%d", day);
            ui_input_set_utf8(&g_app.setDay, dS);
            g_app.store.budget.current_day = day;
            sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
            refresh_data(1);
            return;
        }
        if (ui_pt_in_rect(x, y, g_app.btnSaveProfile.rect)) {
            char fn[24], ln[24], em[64], ph[24];
            ui_input_get_utf8(&g_app.setFirstName, fn, sizeof(fn));
            ui_input_get_utf8(&g_app.setLastName,  ln, sizeof(ln));
            ui_input_get_utf8(&g_app.setEmail,     em, sizeof(em));
            ui_input_get_utf8(&g_app.setPhone,     ph, sizeof(ph));
            if (fn[0] == '\0') { show_toast(L"First name cannot be empty"); return; }
            const CountryPreset *cp = &SPENDWISE_COUNTRIES[g_app.setCountry.selected];
            sw_set_profile(&g_app.store, fn, ln, em, ph, cp->country,
                           g_app.setAvatar, g_app.setTheme);
            sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
            refresh_data(1);
            show_toast(L"Profile & theme saved");
            return;
        }
        if (ui_pt_in_rect(x, y, g_app.btnSaveBudget.rect)) {
            char bS[32], sS[32], mS[16], dS[16], tS[16];
            ui_input_get_utf8(&g_app.setBudgetAmt, bS, sizeof(bS));
            ui_input_get_utf8(&g_app.setSavings,   sS, sizeof(sS));
            ui_input_get_utf8(&g_app.setMonth, mS, sizeof(mS));
            ui_input_get_utf8(&g_app.setDay, dS, sizeof(dS));
            ui_input_get_utf8(&g_app.setThresh, tS, sizeof(tS));
            float bud = strtof(bS, NULL);
            float sav = (sS[0] != '\0') ? strtof(sS, NULL) : 0.0f;
            int day = atoi(dS);
            float thr = strtof(tS, NULL);
            if (bud <= 0.0f) { show_toast(L"Enter an allowance > 0"); return; }
            if (sav < 0.0f) sav = 0.0f;
            if (sav >= bud) { show_toast(L"Savings goal must be less than allowance"); return; }
            if (!sw_is_valid_month(mS)) { show_toast(L"Month must be YYYY-MM"); return; }
            int dim = sw_days_in_month_str(mS);
            if (day < 1 || day > dim) { show_toast(L"Day out of range for month"); return; }
            if (thr <= 0.0f || thr > 100.0f) thr = 80.0f;
            sw_set_monthly_allowance_with_goal(&g_app.store, bud, sav);
            snprintf(g_app.store.budget.active_month, sizeof(g_app.store.budget.active_month), "%.7s", mS);
            g_app.store.budget.current_day = day;
            g_app.store.budget.alert_threshold_pct = thr;
            sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
            refresh_data(1);
            show_toast(L"Allowance, savings & date updated");
            return;
        }
        if (ui_pt_in_rect(x, y, g_app.btnLoadDemo.rect)) {
            sw_load_sample_data(&g_app.store);
            sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
            sync_settings_from_store();
            refresh_data(1);
            show_toast(L"Demo dataset loaded");
            return;
        }
        if (ui_pt_in_rect(x, y, g_app.btnResetAll.rect)) {
            sw_clear_all_data(&g_app.store);
            sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
            ui_input_set_utf8(&g_app.obFirstName, "");
            ui_input_set_utf8(&g_app.obLastName, "");
            ui_input_set_utf8(&g_app.obEmail, "");
            ui_input_set_utf8(&g_app.obPhone, "");
            g_app.obFirstName.focused = 1;
            show_toast(L"All data cleared");
            return;
        }
    }
}

/* ==================== Win32 Window Procedure ==================== */

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_CREATE: {
            BOOL dark = FALSE; /* Crisp Apple Light Title Bar */
            DwmSetWindowAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof(dark));

            g_app.hwnd = hwnd;
            if (!d2d_init(&g_app.d2d, hwnd)) return -1;
            init_app_ui();
            SetTimer(hwnd, 1, 16, NULL);
            return 0;
        }
        case WM_GETMINMAXINFO: {
            MINMAXINFO *mmi = (MINMAXINFO *)lp;
            mmi->ptMinTrackSize.x = (LONG)(1040 * g_app.d2d.dpiScale);
            mmi->ptMinTrackSize.y = (LONG)(680 * g_app.d2d.dpiScale);
            return 0;
        }
        case WM_SIZE:
            d2d_resize(&g_app.d2d, LOWORD(lp), HIWORD(lp));
            return 0;
        case WM_TIMER:
            tick_animations();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            BeginPaint(hwnd, &ps);
            render_frame();
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_PRINT:
        case WM_PRINTCLIENT: {
            RECT rc;
            GetClientRect(hwnd, &rc);
            ID2D1HwndRenderTarget *savedRT = NULL;
            ID2D1DCRenderTarget *dcRT = NULL;
            ID2D1SolidColorBrush *savedBr = NULL;
            ID2D1BitmapRenderTarget *savedLow = NULL;
            if (d2d_begin_dc_render(&g_app.d2d, (HDC)wp, &rc, &savedRT, &dcRT, &savedBr, &savedLow)) {
                render_frame();
                d2d_end_dc_render(&g_app.d2d, savedRT, dcRT, savedBr, savedLow);
            }
            return 0;
        }
        case WM_MOUSEMOVE: {
            FLOAT x = (FLOAT)(short)LOWORD(lp) / g_app.d2d.dpiScale;
            FLOAT y = (FLOAT)(short)HIWORD(lp) / g_app.d2d.dpiScale;
            handle_mouse_move(x, y);
            return 0;
        }
        case WM_LBUTTONDOWN: {
            g_app.mouseDown = 1;
            SetCapture(hwnd);
            FLOAT x = (FLOAT)(short)LOWORD(lp) / g_app.d2d.dpiScale;
            FLOAT y = (FLOAT)(short)HIWORD(lp) / g_app.d2d.dpiScale;
            handle_mouse_click(x, y);
            return 0;
        }
        case WM_LBUTTONUP:
            g_app.mouseDown = 0;
            ReleaseCapture();
            return 0;
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wp);
            if (g_app.modal == MODAL_REPORT) {
                g_app.repScrollY = ui_clamp(g_app.repScrollY - (FLOAT)delta * 0.4f, 0.0f, 1800.0f);
            } else if (g_app.page == PAGE_TRANSACTIONS) {
                g_app.txTargetScrollY -= (FLOAT)delta * 0.55f;
            }
            return 0;
        }
        case WM_KEYDOWN:
        case WM_CHAR: {
            if (msg == WM_KEYDOWN && wp == VK_ESCAPE) {
                if (g_app.txCatDD.open || g_app.txMonthDD.open || g_app.txSortDD.open ||
                    g_app.setCountry.open || g_app.obCountry.open) {
                    g_app.txCatDD.open = g_app.txMonthDD.open = g_app.txSortDD.open = 0;
                    g_app.setCountry.open = g_app.obCountry.open = 0;
                    return 0;
                }
                if (g_app.modal != MODAL_NONE) {
                    g_app.modal = MODAL_NONE;
                    return 0;
                }
            }
            if (msg == WM_KEYDOWN && g_app.store.profile.is_configured && (GetKeyState(VK_CONTROL) & 0x8000)) {
                if (wp == 'N' && g_app.modal == MODAL_NONE) { open_expense_modal(0); return 0; }
                if (wp == 'B' && g_app.modal == MODAL_NONE) { open_allowance_modal(); return 0; }
                if (wp == 'E' && g_app.modal == MODAL_NONE) { open_report_modal(); return 0; }
                if (wp == 'F' && g_app.modal == MODAL_NONE) {
                    switch_page(PAGE_TRANSACTIONS);
                    clear_all_focus();
                    g_app.txSearch.focused = 1;
                    return 0;
                }
                if (wp >= '1' && wp <= '4' && g_app.modal == MODAL_NONE) {
                    switch_page((AppPage)(wp - '1'));
                    return 0;
                }
            }
            if (msg == WM_KEYDOWN && wp == VK_RETURN) {
                if (g_app.modal == MODAL_EXPENSE)   { save_expense_from_modal(); return 0; }
                if (g_app.modal == MODAL_ALLOWANCE) { save_allowance_from_modal(); return 0; }
            }
            if (msg == WM_KEYDOWN && wp == VK_TAB) {
                GlassInput *ring[4] = { NULL, NULL, NULL, NULL };
                int rc = 0;
                if (g_app.modal == MODAL_EXPENSE) {
                    ring[0] = &g_app.expAmt; ring[1] = &g_app.expDate; ring[2] = &g_app.expDesc; rc = 3;
                } else if (g_app.modal == MODAL_ALLOWANCE) {
                    ring[0] = &g_app.alwAmt; ring[1] = &g_app.alwSavings; rc = 2;
                } else if (!g_app.store.profile.is_configured) {
                    ring[0] = &g_app.obFirstName; ring[1] = &g_app.obLastName; ring[2] = &g_app.obEmail; ring[3] = &g_app.obPhone; rc = 4;
                } else if (g_app.page == PAGE_SETTINGS) {
                    ring[0] = &g_app.setFirstName; ring[1] = &g_app.setLastName; ring[2] = &g_app.setEmail; ring[3] = &g_app.setPhone; rc = 4;
                }
                if (rc > 0) {
                    int cur = -1;
                    for (int i = 0; i < rc; i++) { if (ring[i]->focused) { cur = i; ring[i]->focused = 0; break; } }
                    ring[(cur + 1) % rc]->focused = 1;
                    return 0;
                }
            }
            GlassInput *fin = get_focused_input();
            if (fin) {
                int res = ui_input_handle_key(fin, hwnd, msg, wp);
                if (res == 2 && fin == &g_app.txSearch) {
                    refresh_data(0);
                }
            }
            return 0;
        }
        case WM_DESTROY:
            KillTimer(hwnd, 1);
            if (g_app.store.profile.is_configured) {
                sw_save_store(&g_app.store, EXPENSES_FILE, BUDGET_FILE, PROFILE_FILE);
            }
            d2d_shutdown(&g_app.d2d);
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev;
    (void)lpCmd;

    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);

    HICON hAppIcon = LoadIconW(hInst, MAKEINTRESOURCEW(101));
    if (!hAppIcon) hAppIcon = LoadIconW(NULL, IDI_APPLICATION);

    WNDCLASSEXW wc;
    memset(&wc, 0, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = hAppIcon;
    wc.hIconSm = hAppIcon;
    wc.lpszClassName = L"SpendWiseGlassWindow";
    RegisterClassExW(&wc);

    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int winW = 1280, winH = 800;
    if (winW > wa.right - wa.left - 32) winW = wa.right - wa.left - 32;
    if (winH > wa.bottom - wa.top - 32) winH = wa.bottom - wa.top - 32;
    int x = wa.left + ((wa.right - wa.left) - winW) / 2;
    int y = wa.top + ((wa.bottom - wa.top) - winH) / 2;

    HWND hwnd = CreateWindowExW(
        0, L"SpendWiseGlassWindow",
        L"SpendWise: Spend Smarter, Live Lighter",
        WS_OVERLAPPEDWINDOW,
        x, y, winW, winH, NULL, NULL, hInst, NULL
    );

    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    CoUninitialize();
    return (int)msg.wParam;
}
