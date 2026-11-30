#ifndef SPENDWISE_UI_H
#define SPENDWISE_UI_H

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define COBJMACROS
#include <windows.h>
#ifdef SW_DEFINE_GUIDS
#include <initguid.h>
#endif
#include <d2d1.h>
#include <dwrite.h>
#include <dwrite_1.h>

#include "spendwise.h"

typedef struct {
    ID2D1Factory *factory;
    ID2D1HwndRenderTarget *rt;
    ID2D1BitmapRenderTarget *auroraLowRT;
    ID2D1Bitmap *auroraBlurBmp;
    ID2D1BitmapBrush *auroraBlurBrush;
    ID2D1SolidColorBrush *solidBrush;
    IDWriteFactory *dw;
    IDWriteTypography *typoTabular;

    IDWriteTextFormat *fHero;
    IDWriteTextFormat *fDisplay;
    IDWriteTextFormat *fTitle;
    IDWriteTextFormat *fSection;
    IDWriteTextFormat *fBody;
    IDWriteTextFormat *fBodyBold;
    IDWriteTextFormat *fLabel;
    IDWriteTextFormat *fSmall;
    IDWriteTextFormat *fMono;

    FLOAT width;
    FLOAT height;
    FLOAT dpiScale;
} D2DContext;

typedef struct {
    D2D1_RECT_F rect;
    wchar_t text[128];
    wchar_t placeholder[64];
    int cursor;
    int selAll;
    int focused;
    int numericOnly;
    int maxLen;
    FLOAT focusAnim;
    FLOAT hoverAnim;
} GlassInput;

typedef enum {
    GB_PRIMARY = 0,
    GB_GLASS   = 1,
    GB_DANGER  = 2,
    GB_SUCCESS = 3,
    GB_GHOST   = 4
} GlassBtnKind;

typedef struct {
    D2D1_RECT_F rect;
    wchar_t label[48];
    GlassBtnKind kind;
    FLOAT hoverAnim;
    FLOAT pressAnim;
    int visible;
} GlassButton;

typedef struct {
    D2D1_RECT_F rect;
    int selected;
    int count;
    const wchar_t **items;
    int open;
    int hoverIdx;
    FLOAT openAnim;
    FLOAT hoverAnim;
} GlassDropdown;

/* Theme & Category Colors */
D2D1_COLOR_F ui_theme_primary(int theme_id, FLOAT alpha);
D2D1_COLOR_F ui_theme_light(int theme_id, FLOAT alpha);
D2D1_COLOR_F ui_theme_dark(int theme_id, FLOAT alpha);
D2D1_COLOR_F ui_cat_color(const char *cat, FLOAT alpha);
D2D1_COLOR_F ui_rgba(UINT8 r, UINT8 g, UINT8 b, FLOAT a);

/* Animation & Geometry Utilities */
FLOAT ui_clamp(FLOAT v, FLOAT lo, FLOAT hi);
FLOAT ui_lerp(FLOAT a, FLOAT b, FLOAT t);
FLOAT ui_ease_out(FLOAT t);
int   ui_pt_in_rect(FLOAT x, FLOAT y, D2D1_RECT_F r);

/* Direct2D Lifecycle & Light Liquid Glass */
int  d2d_init(D2DContext *ctx, HWND hwnd);
void d2d_resize(D2DContext *ctx, UINT w, UINT h);
void d2d_recreate(D2DContext *ctx, HWND hwnd);
void d2d_shutdown(D2DContext *ctx);
int  d2d_begin_dc_render(D2DContext *ctx, HDC hdc, const RECT *rc,
                         ID2D1HwndRenderTarget **savedHwndRT,
                         ID2D1DCRenderTarget **outDcRT,
                         ID2D1SolidColorBrush **savedBrush,
                         ID2D1BitmapRenderTarget **savedLowRT);
void d2d_end_dc_render(D2DContext *ctx,
                       ID2D1HwndRenderTarget *savedHwndRT,
                       ID2D1DCRenderTarget *dcRT,
                       ID2D1SolidColorBrush *savedBrush,
                       ID2D1BitmapRenderTarget *savedLowRT);

void d2d_draw_aurora(D2DContext *ctx, FLOAT timeSec, int theme_id);
void d2d_draw_glass_panel(D2DContext *ctx, D2D1_RECT_F r, FLOAT radius,
                          FLOAT tintAlpha, D2D1_COLOR_F accentRim, FLOAT rimStrength);
ID2D1LinearGradientBrush *d2d_make_linear_grad(
    ID2D1RenderTarget *rt, D2D1_POINT_2F p0, D2D1_POINT_2F p1,
    D2D1_COLOR_F c0, D2D1_COLOR_F c1);

/* Text & Visual Helpers */
void d2d_draw_text(D2DContext *ctx, const wchar_t *text, D2D1_RECT_F r,
                   IDWriteTextFormat *fmt, D2D1_COLOR_F col,
                   DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign);
void d2d_draw_text_styled(D2DContext *ctx, const wchar_t *text, D2D1_RECT_F r,
                          IDWriteTextFormat *fmt, D2D1_COLOR_F col,
                          DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign,
                          FLOAT trackingPt, int useTabular);
FLOAT d2d_measure_text_width(D2DContext *ctx, const wchar_t *text, IDWriteTextFormat *fmt);
void d2d_draw_hairline(D2DContext *ctx, FLOAT x0, FLOAT y0, FLOAT x1, FLOAT y1, FLOAT alpha);
void d2d_draw_daily_chart(D2DContext *ctx, D2D1_RECT_F r, const SpendingAnalytics *a,
                          FLOAT anim, int theme_id, const wchar_t *symW);

/* Vector Fintech Logo, 12 Minimalist Avatars, Icons, Donut Chart */
void d2d_draw_logo(D2DContext *ctx, FLOAT x, FLOAT y, FLOAT size, int theme_id);
void d2d_draw_avatar(D2DContext *ctx, FLOAT cx, FLOAT cy, FLOAT r,
                     int avatar_id, int theme_id, const char *first_name,
                     const char *last_name, FLOAT selectAnim);
void d2d_draw_nav_icon(D2DContext *ctx, int nav_idx, FLOAT cx, FLOAT cy, FLOAT size, D2D1_COLOR_F col);
void d2d_draw_cat_icon(D2DContext *ctx, const char *cat, FLOAT cx, FLOAT cy, FLOAT size, D2D1_COLOR_F col);
void d2d_draw_donut_chart(D2DContext *ctx, FLOAT cx, FLOAT cy, FLOAT outerR, FLOAT innerR,
                          const SpendingAnalytics *a, FLOAT sweepAnim, int hoverSlice,
                          int theme_id);

/* Custom Light Glass Widgets */
void ui_input_init(GlassInput *in, const wchar_t *placeholder, int maxLen, int numericOnly);
void ui_input_set_utf8(GlassInput *in, const char *utf8);
void ui_input_get_utf8(const GlassInput *in, char *out, int outBytes);
int  ui_input_handle_key(GlassInput *in, HWND hwnd, UINT msg, WPARAM wp);
void d2d_draw_glass_input(D2DContext *ctx, const GlassInput *in, int theme_id, ULONGLONG nowMs);

void d2d_draw_glass_button(D2DContext *ctx, const GlassButton *btn, int theme_id);
void d2d_draw_glass_dropdown(D2DContext *ctx, const GlassDropdown *dd, int theme_id, int drawMenuOnly);
D2D1_RECT_F ui_dropdown_menu_rect(const GlassDropdown *dd);

#endif /* SPENDWISE_UI_H */
