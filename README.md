# SpendWise — Spend Smarter, Live Lighter

**SpendWise: Spend Smarter, Live Lighter** is a pure C desktop application crafted with a Light Apple Liquid Glass interface, Segoe UI Variable tabular typography, and precision personal-finance analytics.

## Key Features

- **Clean First-Run Onboarding Studio**: Starts completely blank and guides first-time users through setting their **First Name**, **Last Name**, optional **Email & Phone**, **Country** (with automatic currency detection across 12 currencies), **12 Minimalist Vector Avatars**, and **4 Accent Themes** (`Sapphire`, `Emerald`, `Violet`, `Graphite`).
- **Mid-Month Allowance & Savings Reserve**: Add your monthly allowance post-launch for the auto-detected calendar month and day, optionally protect a **Monthly Savings Reserve**, and track your real-time **Safe Daily Allowance Limit** across the remaining days in the month.
- **Flagship Direct2D + DirectWrite Liquid Glass GUI (`SpendWise.exe`)**:
  - Real-time frosted aurora backdrop, multi-layered ambient shadows, specular glass rims, and hairline dividers.
  - Optical **Segoe UI Variable** typography with OpenType tabular figures (`tnum`) and tracked uppercase eyebrow labels.
  - **Overview Bento Dashboard**: Safe Daily Allowance Limit card with threshold tick mark, Spendable Remaining metrics, interactive **Category Breakdown Donut**, and Recent Activity feed.
  - **Transactions Ledger**: Live search (`Ctrl+F`), category/month filters, multi-column sorting, inline Edit/Delete, and Quick-Amount preset chips in the Add/Edit modal (`Ctrl+N`).
  - **Analytics Studio**: All-category breakdowns, **Daily Spending Pulse Bar Chart** (with dashed Safe Daily Limit line, Peak Day, and Zero-Spend Day metrics), Pace & Projection comparisons, and one-click `.txt` + `.csv` exports.
- **Luminous Coin Prism Identity**: Custom vector emblem (`d2d_draw_logo`) and embedded multi-resolution icon (`res/spendwise.ico`).
- **Console Edition (`SpendWise_CLI.exe`)**: ANSI-styled terminal interface sharing the exact same modular C core.

## Safe Daily Allowance Formula

$$\text{Safe Daily Limit} = \frac{(\text{Monthly Allowance} - \text{Savings Reserve}) - \text{Total Spent}}{\text{Days Remaining in Month}}$$

## Project Structure

```text
SpendWise/
├── include/
│   ├── spendwise.h          # Core Expense, UserProfile, BudgetConfig & Analytics APIs
│   └── spendwise_ui.h       # Direct2D glass rendering & custom widget structs
├── src/
│   ├── spendwise_core.c     # CRUD, profile & country presets, date validation, filter, sort
│   ├── analytics.c          # Savings math, Safe Daily Limit, daily pulse & alert status
│   ├── storage.c            # Plain-text persistence, formatted .txt reports & CSV export
│   ├── d2d_glass.c          # Direct2D + DirectWrite Liquid Glass & tabular typography engine
│   ├── main_gui.c           # 60 FPS animated Onboarding, Dashboard, Analytics & Modals
│   └── main_cli.c           # Terminal edition sharing the C core
├── res/
│   ├── app.rc               # Embedded icon & manifest resource script
│   ├── app.manifest         # PerMonitorV2 DPI & Common Controls v6 manifest
│   └── spendwise.ico        # Multi-resolution Luminous Coin Prism app icon
└── build.bat                # One-click GCC 16 build script
```

## Build & Run

Requires MinGW-w64 `gcc` and `windres`:

```bat
build.bat
SpendWise.exe
```

Or run the console edition:

```bat
SpendWise_CLI.exe
```
