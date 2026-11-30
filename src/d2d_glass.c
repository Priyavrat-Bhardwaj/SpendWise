#define SW_DEFINE_GUIDS
#include "spendwise_ui.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

/* ==================== Color & Math Utilities ==================== */

D2D1_COLOR_F ui_rgba(UINT8 r, UINT8 g, UINT8 b, FLOAT a) {
    D2D1_COLOR_F c = { r / 255.0f, g / 255.0f, b / 255.0f, a };
    return c;
}

D2D1_COLOR_F ui_theme_primary(int theme_id, FLOAT alpha) {
    switch (theme_id) {
        case 1:  return ui_rgba(5, 150, 105, alpha);    /* Emerald */
        case 2:  return ui_rgba(109, 40, 217, alpha);   /* Violet */
        case 3:  return ui_rgba(30, 41, 59, alpha);     /* Graphite */
        default: return ui_rgba(37, 99, 235, alpha);    /* Apple Sapphire */
    }
}

D2D1_COLOR_F ui_theme_light(int theme_id, FLOAT alpha) {
    switch (theme_id) {
        case 1:  return ui_rgba(16, 185, 129, alpha);
        case 2:  return ui_rgba(139, 92, 246, alpha);
        case 3:  return ui_rgba(71, 85, 105, alpha);
        default: return ui_rgba(59, 130, 246, alpha);
    }
}

D2D1_COLOR_F ui_theme_dark(int theme_id, FLOAT alpha) {
    switch (theme_id) {
        case 1:  return ui_rgba(4, 120, 87, alpha);
        case 2:  return ui_rgba(91, 33, 182, alpha);
        case 3:  return ui_rgba(15, 23, 42, alpha);
        default: return ui_rgba(29, 78, 216, alpha);
    }
}

D2D1_COLOR_F ui_cat_color(const char *cat, FLOAT alpha) {
    if (!cat) return ui_rgba(100, 116, 139, alpha);
    if (_stricmp(cat, "Food") == 0)          return ui_rgba(234, 88, 12, alpha);
    if (_stricmp(cat, "Transport") == 0)     return ui_rgba(14, 165, 233, alpha);
    if (_stricmp(cat, "Shopping") == 0)      return ui_rgba(147, 51, 234, alpha);
    if (_stricmp(cat, "Education") == 0)     return ui_rgba(16, 185, 129, alpha);
    if (_stricmp(cat, "Entertainment") == 0) return ui_rgba(236, 72, 153, alpha);
    if (_stricmp(cat, "Subscriptions") == 0) return ui_rgba(79, 70, 229, alpha);
    return ui_rgba(100, 116, 139, alpha);
}

FLOAT ui_clamp(FLOAT v, FLOAT lo, FLOAT hi) {
    return (v < lo) ? lo : ((v > hi) ? hi : v);
}

FLOAT ui_lerp(FLOAT a, FLOAT b, FLOAT t) {
    return a + (b - a) * ui_clamp(t, 0.0f, 1.0f);
}

FLOAT ui_ease_out(FLOAT t) {
    FLOAT inv = 1.0f - ui_clamp(t, 0.0f, 1.0f);
    return 1.0f - inv * inv * inv;
}

int ui_pt_in_rect(FLOAT x, FLOAT y, D2D1_RECT_F r) {
    return (x >= r.left && x <= r.right && y >= r.top && y <= r.bottom);
}

/* ==================== Direct2D Lifecycle ==================== */

static void create_text_format(D2DContext *ctx, const wchar_t *family,
                               DWRITE_FONT_WEIGHT w, FLOAT size, IDWriteTextFormat **out) {
    HRESULT hr = IDWriteFactory_CreateTextFormat(
        ctx->dw, family, NULL, w, DWRITE_FONT_STYLE_NORMAL,
        DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", out
    );
    if (FAILED(hr) || *out == NULL) {
        IDWriteFactory_CreateTextFormat(
            ctx->dw, L"Segoe UI", NULL, w, DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL, size, L"en-us", out
        );
    }
    if (*out) {
        IDWriteTextFormat_SetWordWrapping(*out, DWRITE_WORD_WRAPPING_NO_WRAP);
        DWRITE_TRIMMING trim = { DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        IDWriteTextFormat_SetTrimming(*out, &trim, NULL);
    }
}

static void release_rt_resources(D2DContext *ctx) {
    if (ctx->auroraBlurBrush) { ID2D1BitmapBrush_Release(ctx->auroraBlurBrush); ctx->auroraBlurBrush = NULL; }
    if (ctx->auroraBlurBmp)   { ID2D1Bitmap_Release(ctx->auroraBlurBmp); ctx->auroraBlurBmp = NULL; }
    if (ctx->auroraLowRT)     { ID2D1BitmapRenderTarget_Release(ctx->auroraLowRT); ctx->auroraLowRT = NULL; }
    if (ctx->solidBrush)      { ID2D1SolidColorBrush_Release(ctx->solidBrush); ctx->solidBrush = NULL; }
    if (ctx->rt)              { ID2D1HwndRenderTarget_Release(ctx->rt); ctx->rt = NULL; }
}

static int ensure_rt(D2DContext *ctx, HWND hwnd) {
    if (ctx->rt) return 1;

    RECT rc;
    GetClientRect(hwnd, &rc);
    UINT pxW = (UINT)(rc.right - rc.left);
    UINT pxH = (UINT)(rc.bottom - rc.top);
    if (pxW < 1) pxW = 1;
    if (pxH < 1) pxH = 1;

    D2D1_RENDER_TARGET_PROPERTIES rtProps = {
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE },
        96.0f, 96.0f, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT
    };
    D2D1_HWND_RENDER_TARGET_PROPERTIES hwndProps = {
        hwnd, { pxW, pxH }, D2D1_PRESENT_OPTIONS_NONE
    };

    HRESULT hr = ID2D1Factory_CreateHwndRenderTarget(
        ctx->factory, &rtProps, &hwndProps, &ctx->rt
    );
    if (FAILED(hr) || !ctx->rt) return 0;

    ID2D1HwndRenderTarget_SetDpi(ctx->rt, 96.0f * ctx->dpiScale, 96.0f * ctx->dpiScale);
    ctx->width  = (FLOAT)pxW / ctx->dpiScale;
    ctx->height = (FLOAT)pxH / ctx->dpiScale;

    D2D1_COLOR_F white = { 1, 1, 1, 1 };
    ID2D1HwndRenderTarget_CreateSolidColorBrush(ctx->rt, &white, NULL, &ctx->solidBrush);

    D2D1_SIZE_F blurSize = { 36.0f, 22.0f };
    D2D1_SIZE_U blurPx   = { 36, 22 };
    (ctx->rt)->lpVtbl->Base.CreateCompatibleRenderTarget(
        (ID2D1RenderTarget *)ctx->rt, &blurSize, &blurPx, NULL,
        D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &ctx->auroraLowRT
    );
    return 1;
}

int d2d_init(D2DContext *ctx, HWND hwnd) {
    memset(ctx, 0, sizeof(D2DContext));
    HDC hdc = GetDC(hwnd);
    UINT dpi = (UINT)GetDeviceCaps(hdc, LOGPIXELSX);
    ReleaseDC(hwnd, hdc);
    ctx->dpiScale = (dpi > 0) ? ((FLOAT)dpi / 96.0f) : 1.0f;

    D2D1_FACTORY_OPTIONS opt = { D2D1_DEBUG_LEVEL_NONE };
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                 &IID_ID2D1Factory, &opt, (void **)&ctx->factory))) {
        return 0;
    }

    if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,
                                   &IID_IDWriteFactory, (IUnknown **)&ctx->dw))) {
        return 0;
    }

    const wchar_t *uiFont = L"Segoe UI Variable";
    create_text_format(ctx, uiFont, DWRITE_FONT_WEIGHT_BOLD,      34.0f, &ctx->fHero);
    create_text_format(ctx, uiFont, DWRITE_FONT_WEIGHT_BOLD,      25.0f, &ctx->fDisplay);
    create_text_format(ctx, uiFont, DWRITE_FONT_WEIGHT_SEMI_BOLD, 20.0f, &ctx->fTitle);
    create_text_format(ctx, uiFont, DWRITE_FONT_WEIGHT_SEMI_BOLD, 15.0f, &ctx->fSection);
    create_text_format(ctx, uiFont, DWRITE_FONT_WEIGHT_NORMAL,    13.2f, &ctx->fBody);
    create_text_format(ctx, uiFont, DWRITE_FONT_WEIGHT_SEMI_BOLD, 13.2f, &ctx->fBodyBold);
    create_text_format(ctx, uiFont, DWRITE_FONT_WEIGHT_BOLD,       9.8f, &ctx->fLabel);
    create_text_format(ctx, uiFont, DWRITE_FONT_WEIGHT_NORMAL,    11.5f, &ctx->fSmall);
    create_text_format(ctx, L"Consolas", DWRITE_FONT_WEIGHT_NORMAL, 11.5f, &ctx->fMono);

    if (ctx->fBody)  IDWriteTextFormat_SetWordWrapping(ctx->fBody, DWRITE_WORD_WRAPPING_WRAP);
    if (ctx->fSmall) IDWriteTextFormat_SetWordWrapping(ctx->fSmall, DWRITE_WORD_WRAPPING_WRAP);

    if (SUCCEEDED(IDWriteFactory_CreateTypography(ctx->dw, &ctx->typoTabular)) && ctx->typoTabular) {
        DWRITE_FONT_FEATURE tnumFeat = { DWRITE_FONT_FEATURE_TAG_TABULAR_FIGURES, 1 };
        IDWriteTypography_AddFontFeature(ctx->typoTabular, tnumFeat);
    }

    return ensure_rt(ctx, hwnd);
}

void d2d_resize(D2DContext *ctx, UINT w, UINT h) {
    if (!ctx->rt || w < 1 || h < 1) return;
    D2D1_SIZE_U sz = { w, h };
    ID2D1HwndRenderTarget_Resize(ctx->rt, &sz);
    ctx->width  = (FLOAT)w / ctx->dpiScale;
    ctx->height = (FLOAT)h / ctx->dpiScale;
}

void d2d_recreate(D2DContext *ctx, HWND hwnd) {
    release_rt_resources(ctx);
    ensure_rt(ctx, hwnd);
}

int d2d_begin_dc_render(D2DContext *ctx, HDC hdc, const RECT *rc,
                        ID2D1HwndRenderTarget **savedHwndRT,
                        ID2D1DCRenderTarget **outDcRT,
                        ID2D1SolidColorBrush **savedBrush,
                        ID2D1BitmapRenderTarget **savedLowRT) {
    D2D1_RENDER_TARGET_PROPERTIES props = {
        D2D1_RENDER_TARGET_TYPE_SOFTWARE,
        { DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE },
        96.0f, 96.0f, D2D1_RENDER_TARGET_USAGE_NONE, D2D1_FEATURE_LEVEL_DEFAULT
    };
    ID2D1DCRenderTarget *dcRT = NULL;
    if (FAILED(ID2D1Factory_CreateDCRenderTarget(ctx->factory, &props, &dcRT)) || !dcRT) {
        return 0;
    }
    if (FAILED(ID2D1DCRenderTarget_BindDC(dcRT, hdc, rc))) {
        ID2D1DCRenderTarget_Release(dcRT);
        return 0;
    }
    (dcRT)->lpVtbl->Base.SetDpi((ID2D1RenderTarget *)dcRT, 96.0f * ctx->dpiScale, 96.0f * ctx->dpiScale);

    *savedHwndRT = ctx->rt;
    *savedBrush  = ctx->solidBrush;
    *savedLowRT  = ctx->auroraLowRT;
    *outDcRT     = dcRT;

    if (ctx->auroraBlurBrush) { ID2D1BitmapBrush_Release(ctx->auroraBlurBrush); ctx->auroraBlurBrush = NULL; }
    if (ctx->auroraBlurBmp)   { ID2D1Bitmap_Release(ctx->auroraBlurBmp); ctx->auroraBlurBmp = NULL; }

    ctx->rt = (ID2D1HwndRenderTarget *)dcRT;
    D2D1_COLOR_F white = { 1, 1, 1, 1 };
    (dcRT)->lpVtbl->Base.CreateSolidColorBrush((ID2D1RenderTarget *)dcRT, &white, NULL, &ctx->solidBrush);
    D2D1_SIZE_F blurSize = { 36.0f, 22.0f };
    D2D1_SIZE_U blurPx   = { 36, 22 };
    ctx->auroraLowRT = NULL;
    (dcRT)->lpVtbl->Base.CreateCompatibleRenderTarget(
        (ID2D1RenderTarget *)dcRT, &blurSize, &blurPx, NULL,
        D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &ctx->auroraLowRT
    );
    return 1;
}

void d2d_end_dc_render(D2DContext *ctx,
                       ID2D1HwndRenderTarget *savedHwndRT,
                       ID2D1DCRenderTarget *dcRT,
                       ID2D1SolidColorBrush *savedBrush,
                       ID2D1BitmapRenderTarget *savedLowRT) {
    if (ctx->auroraBlurBrush) { ID2D1BitmapBrush_Release(ctx->auroraBlurBrush); ctx->auroraBlurBrush = NULL; }
    if (ctx->auroraBlurBmp)   { ID2D1Bitmap_Release(ctx->auroraBlurBmp); ctx->auroraBlurBmp = NULL; }
    if (ctx->auroraLowRT)     { ID2D1BitmapRenderTarget_Release(ctx->auroraLowRT); }
    if (ctx->solidBrush)      { ID2D1SolidColorBrush_Release(ctx->solidBrush); }
    if (dcRT)                 { ID2D1DCRenderTarget_Release(dcRT); }

    ctx->rt          = savedHwndRT;
    ctx->solidBrush  = savedBrush;
    ctx->auroraLowRT = savedLowRT;
}

void d2d_shutdown(D2DContext *ctx) {
    release_rt_resources(ctx);
    if (ctx->typoTabular) IDWriteTypography_Release(ctx->typoTabular);
    if (ctx->fHero)       IDWriteTextFormat_Release(ctx->fHero);
    if (ctx->fDisplay)  IDWriteTextFormat_Release(ctx->fDisplay);
    if (ctx->fTitle)    IDWriteTextFormat_Release(ctx->fTitle);
    if (ctx->fSection)  IDWriteTextFormat_Release(ctx->fSection);
    if (ctx->fBody)     IDWriteTextFormat_Release(ctx->fBody);
    if (ctx->fBodyBold) IDWriteTextFormat_Release(ctx->fBodyBold);
    if (ctx->fLabel)    IDWriteTextFormat_Release(ctx->fLabel);
    if (ctx->fSmall)    IDWriteTextFormat_Release(ctx->fSmall);
    if (ctx->fMono)     IDWriteTextFormat_Release(ctx->fMono);
    if (ctx->dw)        IDWriteFactory_Release(ctx->dw);
    if (ctx->factory)   ID2D1Factory_Release(ctx->factory);
    memset(ctx, 0, sizeof(D2DContext));
}

/* ==================== Gradient Helpers ==================== */

ID2D1LinearGradientBrush *d2d_make_linear_grad(
    ID2D1RenderTarget *rt, D2D1_POINT_2F p0, D2D1_POINT_2F p1,
    D2D1_COLOR_F c0, D2D1_COLOR_F c1) {
    D2D1_GRADIENT_STOP stops[2] = { { 0.0f, c0 }, { 1.0f, c1 } };
    ID2D1GradientStopCollection *gsc = NULL;
    (rt)->lpVtbl->CreateGradientStopCollection(
        rt, stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &gsc
    );
    if (!gsc) return NULL;
    D2D1_LINEAR_GRADIENT_BRUSH_PROPERTIES lgp = { p0, p1 };
    ID2D1LinearGradientBrush *br = NULL;
    (rt)->lpVtbl->CreateLinearGradientBrush(rt, &lgp, NULL, gsc, &br);
    ID2D1GradientStopCollection_Release(gsc);
    return br;
}

static ID2D1RadialGradientBrush *make_radial_orb(
    ID2D1RenderTarget *rt, D2D1_POINT_2F center, FLOAT rx, FLOAT ry,
    D2D1_COLOR_F inner, D2D1_COLOR_F outer) {
    D2D1_GRADIENT_STOP stops[2] = { { 0.0f, inner }, { 1.0f, outer } };
    ID2D1GradientStopCollection *gsc = NULL;
    (rt)->lpVtbl->CreateGradientStopCollection(
        rt, stops, 2, D2D1_GAMMA_2_2, D2D1_EXTEND_MODE_CLAMP, &gsc
    );
    if (!gsc) return NULL;
    D2D1_RADIAL_GRADIENT_BRUSH_PROPERTIES rgp = { center, { 0.0f, 0.0f }, rx, ry };
    ID2D1RadialGradientBrush *br = NULL;
    (rt)->lpVtbl->CreateRadialGradientBrush(rt, &rgp, NULL, gsc, &br);
    ID2D1GradientStopCollection_Release(gsc);
    return br;
}

/* ==================== Apple Light Pastel Mesh + Liquid Glass ==================== */

static void draw_aurora_scene(ID2D1RenderTarget *rt, FLOAT w, FLOAT h, FLOAT t, int theme_id) {
    D2D1_COLOR_F base = ui_rgba(241, 245, 252, 1.0f);
    (rt)->lpVtbl->Clear(rt, &base);

    D2D1_COLOR_F accent = ui_theme_light(theme_id, 0.24f);
    D2D1_COLOR_F zero   = ui_rgba(241, 245, 252, 0.0f);

    struct {
        FLOAT x, y, rx, ry;
        D2D1_COLOR_F col;
    } orbs[4] = {
        { w * (0.14f + 0.06f * sinf(t * 0.30f)), h * (0.16f + 0.05f * cosf(t * 0.22f)),
          w * 0.46f, h * 0.56f, accent },
        { w * (0.86f + 0.05f * cosf(t * 0.25f)), h * (0.14f + 0.06f * sinf(t * 0.20f)),
          w * 0.44f, h * 0.54f, ui_rgba(147, 197, 253, 0.36f) },
        { w * (0.72f + 0.07f * sinf(t * 0.19f)), h * (0.86f + 0.05f * cosf(t * 0.27f)),
          w * 0.48f, h * 0.52f, ui_rgba(167, 243, 208, 0.30f) },
        { w * (0.20f + 0.05f * cosf(t * 0.17f)), h * (0.84f + 0.06f * sinf(t * 0.24f)),
          w * 0.42f, h * 0.48f, ui_rgba(221, 214, 254, 0.32f) }
    };

    for (int i = 0; i < 4; i++) {
        ID2D1RadialGradientBrush *rb = make_radial_orb(
            rt, (D2D1_POINT_2F){ orbs[i].x, orbs[i].y },
            orbs[i].rx, orbs[i].ry, orbs[i].col, zero
        );
        if (rb) {
            D2D1_ELLIPSE el = { { orbs[i].x, orbs[i].y }, orbs[i].rx, orbs[i].ry };
            (rt)->lpVtbl->FillEllipse(rt, &el, (ID2D1Brush *)rb);
            ID2D1RadialGradientBrush_Release(rb);
        }
    }
}

void d2d_draw_aurora(D2DContext *ctx, FLOAT timeSec, int theme_id) {
    draw_aurora_scene((ID2D1RenderTarget *)ctx->rt, ctx->width, ctx->height, timeSec, theme_id);

    if (ctx->auroraLowRT) {
        ID2D1RenderTarget *lowRT = (ID2D1RenderTarget *)ctx->auroraLowRT;
        (lowRT)->lpVtbl->BeginDraw(lowRT);
        draw_aurora_scene(lowRT, 36.0f, 22.0f, timeSec, theme_id);
        (lowRT)->lpVtbl->EndDraw(lowRT, NULL, NULL);

        if (ctx->auroraBlurBmp)   { ID2D1Bitmap_Release(ctx->auroraBlurBmp); ctx->auroraBlurBmp = NULL; }
        if (ctx->auroraBlurBrush) { ID2D1BitmapBrush_Release(ctx->auroraBlurBrush); ctx->auroraBlurBrush = NULL; }

        ID2D1BitmapRenderTarget_GetBitmap(ctx->auroraLowRT, &ctx->auroraBlurBmp);
        if (ctx->auroraBlurBmp) {
            D2D1_BITMAP_BRUSH_PROPERTIES bbp = {
                D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP,
                D2D1_BITMAP_INTERPOLATION_MODE_LINEAR
            };
            D2D1_MATRIX_3X2_F scaleM = {
                .m11 = ctx->width / 36.0f, .m12 = 0.0f,
                .m21 = 0.0f,               .m22 = ctx->height / 22.0f,
                .dx  = 0.0f,               .dy  = 0.0f
            };
            D2D1_BRUSH_PROPERTIES bp = { 1.0f, scaleM };
            (ctx->rt)->lpVtbl->Base.CreateBitmapBrush(
                (ID2D1RenderTarget *)ctx->rt, ctx->auroraBlurBmp, &bbp, &bp, &ctx->auroraBlurBrush
            );
        }
    }
}

void d2d_draw_glass_panel(D2DContext *ctx, D2D1_RECT_F r, FLOAT radius,
                          FLOAT tintAlpha, D2D1_COLOR_F accentRim, FLOAT rimStrength) {
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;

    /* 1. Multi-layered Apple ambient elevation shadows */
    for (int s = 3; s >= 1; s--) {
        FLOAT expand = (FLOAT)(s * 4);
        FLOAT dy = (FLOAT)(s * s + s * 2);
        D2D1_ROUNDED_RECT sr = {
            { r.left - expand * 0.35f, r.top + dy * 0.45f,
              r.right + expand * 0.35f, r.bottom + dy },
            radius + expand * 0.25f, radius + expand * 0.25f
        };
        FLOAT a = (s == 3) ? 0.022f : ((s == 2) ? 0.036f : 0.052f);
        D2D1_COLOR_F shCol = ui_rgba(15, 23, 42, a);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &shCol);
        (rt)->lpVtbl->FillRoundedRectangle(rt, &sr, (ID2D1Brush *)ctx->solidBrush);
    }

    D2D1_ROUNDED_RECT rr = { r, radius, radius };

    /* 2. Frosted diffused backdrop layer */
    if (ctx->auroraBlurBrush) {
        (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->auroraBlurBrush);
    }

    /* 3. Translucent frosted white glass tint */
    FLOAT topA = ui_clamp(0.46f + tintAlpha * 0.42f, 0.50f, 0.90f);
    FLOAT botA = ui_clamp(0.32f + tintAlpha * 0.40f, 0.38f, 0.84f);
    ID2D1LinearGradientBrush *glassGrad = d2d_make_linear_grad(
        rt,
        (D2D1_POINT_2F){ r.left, r.top },
        (D2D1_POINT_2F){ r.left, r.bottom },
        ui_rgba(255, 255, 255, topA),
        ui_rgba(248, 250, 255, botA)
    );
    if (glassGrad) {
        (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)glassGrad);
        ID2D1LinearGradientBrush_Release(glassGrad);
    }

    /* 4. Top specular light refraction band */
    D2D1_ROUNDED_RECT innerTop = {
        { r.left + 1.0f, r.top + 1.0f, r.right - 1.0f, r.top + ui_clamp((r.bottom - r.top) * 0.35f, 16.0f, 64.0f) },
        radius - 1.0f, radius - 1.0f
    };
    ID2D1LinearGradientBrush *sheenGrad = d2d_make_linear_grad(
        rt,
        (D2D1_POINT_2F){ r.left, r.top },
        (D2D1_POINT_2F){ r.left, innerTop.rect.bottom },
        ui_rgba(255, 255, 255, 0.42f),
        ui_rgba(255, 255, 255, 0.0f)
    );
    if (sheenGrad) {
        (rt)->lpVtbl->FillRoundedRectangle(rt, &innerTop, (ID2D1Brush *)sheenGrad);
        ID2D1LinearGradientBrush_Release(sheenGrad);
    }

    /* 5. Crisp Apple Liquid Glass 1px rim */
    D2D1_COLOR_F rimTop = {
        ui_lerp(1.0f, accentRim.r, rimStrength * 0.65f),
        ui_lerp(1.0f, accentRim.g, rimStrength * 0.65f),
        ui_lerp(1.0f, accentRim.b, rimStrength * 0.65f),
        ui_lerp(0.95f, 0.72f, rimStrength)
    };
    D2D1_COLOR_F rimBot = {
        ui_lerp(0.86f, accentRim.r, rimStrength * 0.45f),
        ui_lerp(0.90f, accentRim.g, rimStrength * 0.45f),
        ui_lerp(0.96f, accentRim.b, rimStrength * 0.45f),
        ui_lerp(0.65f, 0.40f, rimStrength)
    };
    ID2D1LinearGradientBrush *rimGrad = d2d_make_linear_grad(
        rt,
        (D2D1_POINT_2F){ r.left, r.top },
        (D2D1_POINT_2F){ r.right, r.bottom },
        rimTop, rimBot
    );
    if (rimGrad) {
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &rr, (ID2D1Brush *)rimGrad, 1.25f, NULL);
        ID2D1LinearGradientBrush_Release(rimGrad);
    }
}

/* ==================== Text & Visual Helpers ==================== */

void d2d_draw_text_styled(D2DContext *ctx, const wchar_t *text, D2D1_RECT_F r,
                          IDWriteTextFormat *fmt, D2D1_COLOR_F col,
                          DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign,
                          FLOAT trackingPt, int useTabular) {
    if (!text || text[0] == L'\0' || !fmt || !ctx->rt || !ctx->dw) return;
    UINT32 len = (UINT32)wcslen(text);
    FLOAT boxW = (r.right > r.left) ? (r.right - r.left) : 1.0f;
    FLOAT boxH = (r.bottom > r.top) ? (r.bottom - r.top) : 1.0f;

    IDWriteTextFormat_SetTextAlignment(fmt, align);
    IDWriteTextFormat_SetParagraphAlignment(fmt, valign);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &col);

    IDWriteTextLayout *layout = NULL;
    if (SUCCEEDED(IDWriteFactory_CreateTextLayout(ctx->dw, text, len, fmt, boxW, boxH, &layout)) && layout) {
        DWRITE_TEXT_RANGE fullRange = { 0, len };
        if (useTabular && ctx->typoTabular) {
            IDWriteTextLayout_SetTypography(layout, ctx->typoTabular, fullRange);
        }
        if (trackingPt > 0.01f || trackingPt < -0.01f) {
            IDWriteTextLayout1 *l1 = NULL;
            if (SUCCEEDED(IDWriteTextLayout_QueryInterface(layout, &IID_IDWriteTextLayout1, (void **)&l1)) && l1) {
                IDWriteTextLayout1_SetCharacterSpacing(l1, trackingPt * 0.45f, trackingPt * 0.55f, 0.0f, fullRange);
                IDWriteTextLayout1_Release(l1);
            }
        }
        D2D1_POINT_2F origin = { r.left, r.top };
        (ctx->rt)->lpVtbl->Base.DrawTextLayout(
            (ID2D1RenderTarget *)ctx->rt, origin, layout,
            (ID2D1Brush *)ctx->solidBrush, D2D1_DRAW_TEXT_OPTIONS_CLIP
        );
        IDWriteTextLayout_Release(layout);
    } else {
        (ctx->rt)->lpVtbl->Base.DrawText(
            (ID2D1RenderTarget *)ctx->rt, text, len,
            fmt, &r, (ID2D1Brush *)ctx->solidBrush,
            D2D1_DRAW_TEXT_OPTIONS_CLIP, DWRITE_MEASURING_MODE_NATURAL
        );
    }
}

void d2d_draw_text(D2DContext *ctx, const wchar_t *text, D2D1_RECT_F r,
                   IDWriteTextFormat *fmt, D2D1_COLOR_F col,
                   DWRITE_TEXT_ALIGNMENT align, DWRITE_PARAGRAPH_ALIGNMENT valign) {
    FLOAT track = 0.0f;
    int tnum = 1;
    if (fmt == ctx->fLabel)      track = 0.72f;
    else if (fmt == ctx->fHero)  track = -0.35f;
    else if (fmt == ctx->fTitle) track = -0.15f;
    d2d_draw_text_styled(ctx, text, r, fmt, col, align, valign, track, tnum);
}

void d2d_draw_hairline(D2DContext *ctx, FLOAT x0, FLOAT y0, FLOAT x1, FLOAT y1, FLOAT alpha) {
    if (!ctx->rt) return;
    D2D1_COLOR_F lc = ui_rgba(15, 23, 42, alpha);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &lc);
    D2D1_POINT_2F p0 = { x0, y0 };
    D2D1_POINT_2F p1 = { x1, y1 };
    (ctx->rt)->lpVtbl->Base.DrawLine((ID2D1RenderTarget *)ctx->rt, p0, p1, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);
}

void d2d_draw_daily_chart(D2DContext *ctx, D2D1_RECT_F r, const SpendingAnalytics *a,
                          FLOAT anim, int theme_id, const wchar_t *symW) {
    if (!ctx->rt || !a) return;
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;
    int days = (a->days_in_month >= 28 && a->days_in_month <= 31) ? a->days_in_month : 30;

    float maxVal = (a->allowance_set && a->safe_daily_limit > 0.0f) ? a->safe_daily_limit * 1.35f : 100.0f;
    if (a->peak_day_amount > maxVal) maxVal = a->peak_day_amount * 1.12f;
    if (maxVal < 10.0f) maxVal = 100.0f;

    FLOAT plotL = r.left + 44.0f;
    FLOAT plotR = r.right - 8.0f;
    FLOAT plotT = r.top + 8.0f;
    FLOAT plotB = r.bottom - 22.0f;
    FLOAT plotW = plotR - plotL;
    FLOAT plotH = plotB - plotT;
    if (plotW < 60.0f || plotH < 40.0f) return;

    /* Subtle horizontal grid lines (0%, 50%, 100%) */
    for (int g = 0; g <= 2; g++) {
        FLOAT gy = plotB - (FLOAT)g * 0.5f * plotH;
        D2D1_COLOR_F gc = ui_rgba(15, 23, 42, (g == 0) ? 0.12f : 0.055f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &gc);
        D2D1_POINT_2F p0 = { plotL, gy }, p1 = { plotR, gy };
        (rt)->lpVtbl->DrawLine(rt, p0, p1, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);

        wchar_t wTick[24];
        if (g == 0) swprintf(wTick, 24, L"0");
        else if (g == 1) swprintf(wTick, 24, L"%.0f", maxVal * 0.5f);
        else swprintf(wTick, 24, L"%.0f", maxVal);
        d2d_draw_text(ctx, wTick, (D2D1_RECT_F){ r.left - 2.0f, gy - 8.0f, plotL - 8.0f, gy + 8.0f },
                      ctx->fSmall, ui_rgba(100, 116, 139, 0.85f),
                      DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    /* Daily bars */
    FLOAT step = plotW / (FLOAT)days;
    FLOAT barW = ui_clamp(step * 0.60f, 3.5f, 14.0f);
    for (int d = 1; d <= days; d++) {
        FLOAT v = a->daily_totals[d - 1];
        FLOAT cx = plotL + ((FLOAT)d - 0.5f) * step;
        FLOAT bx0 = cx - barW * 0.5f;
        FLOAT bx1 = cx + barW * 0.5f;

        /* Subtle inactive day track dot / placeholder up to current_day */
        if (v <= 0.01f) {
            D2D1_COLOR_F dc = ui_rgba(15, 23, 42, (d <= a->current_day) ? 0.10f : 0.04f);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &dc);
            D2D1_ROUNDED_RECT dot = { { bx0, plotB - 3.0f, bx1, plotB }, 1.5f, 1.5f };
            (rt)->lpVtbl->FillRoundedRectangle(rt, &dot, (ID2D1Brush *)ctx->solidBrush);
        } else {
            FLOAT bh = ui_clamp((v / maxVal) * plotH * anim, 4.0f, plotH);
            D2D1_ROUNDED_RECT br = { { bx0, plotB - bh, bx1, plotB }, barW * 0.35f, barW * 0.35f };
            int overLimit = (a->allowance_set && a->safe_daily_limit > 0.0f && v > a->safe_daily_limit);
            D2D1_COLOR_F bc = overLimit
                ? ui_rgba(234, 88, 12, 0.88f)
                : ((d == a->current_day) ? ui_theme_primary(theme_id, 0.96f) : ui_theme_light(theme_id, 0.72f));
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bc);
            (rt)->lpVtbl->FillRoundedRectangle(rt, &br, (ID2D1Brush *)ctx->solidBrush);
        }

        if (d == 1 || d == 5 || d == 10 || d == 15 || d == 20 || d == 25 || d == days) {
            wchar_t wD[8];
            swprintf(wD, 8, L"%d", d);
            d2d_draw_text(ctx, wD, (D2D1_RECT_F){ cx - 12.0f, plotB + 3.0f, cx + 12.0f, r.bottom },
                          ctx->fSmall,
                          (d == a->current_day) ? ui_theme_primary(theme_id, 1.0f) : ui_rgba(100, 116, 139, 0.88f),
                          DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }

    /* Dashed Safe Daily Limit Reference Line */
    if (a->allowance_set && a->safe_daily_limit > 0.0f) {
        FLOAT sy = plotB - ui_clamp((a->safe_daily_limit / maxVal) * plotH, 4.0f, plotH - 4.0f);
        D2D1_COLOR_F lc = ui_theme_primary(theme_id, 0.78f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &lc);
        for (FLOAT dx = plotL; dx < plotR - 4.0f; dx += 9.0f) {
            FLOAT dx2 = dx + 5.0f;
            if (dx2 > plotR) dx2 = plotR;
            D2D1_POINT_2F p0 = { dx, sy }, p1 = { dx2, sy };
            (rt)->lpVtbl->DrawLine(rt, p0, p1, (ID2D1Brush *)ctx->solidBrush, 1.4f, NULL);
        }
        wchar_t wSafeTag[40];
        swprintf(wSafeTag, 40, L"Safe: %ls%.0f/d", symW ? symW : L"", a->safe_daily_limit);
        d2d_draw_text(ctx, wSafeTag, (D2D1_RECT_F){ plotR - 118.0f, sy - 16.0f, plotR, sy - 1.0f },
                      ctx->fSmall, ui_theme_primary(theme_id, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_TRAILING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }
}

FLOAT d2d_measure_text_width(D2DContext *ctx, const wchar_t *text, IDWriteTextFormat *fmt) {
    if (!text || text[0] == L'\0' || !fmt || !ctx->dw) return 0.0f;
    IDWriteTextLayout *layout = NULL;
    HRESULT hr = IDWriteFactory_CreateTextLayout(
        ctx->dw, text, (UINT32)wcslen(text), fmt, 2000.0f, 100.0f, &layout
    );
    if (FAILED(hr) || !layout) return 0.0f;
    DWRITE_TEXT_METRICS m;
    memset(&m, 0, sizeof(m));
    IDWriteTextLayout_GetMetrics(layout, &m);
    IDWriteTextLayout_Release(layout);
    return m.widthIncludingTrailingWhitespace;
}

/* ==================== Modern Fintech Vector Logo (Luminous Coin Prism) ==================== */

void d2d_draw_logo(D2DContext *ctx, FLOAT x, FLOAT y, FLOAT size, int theme_id) {
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;
    (void)theme_id;

    /* Soft ambient drop shadow */
    D2D1_ROUNDED_RECT sh = { { x + size * 0.03f, y + size * 0.07f, x + size * 0.97f, y + size * 1.03f }, size * 0.28f, size * 0.28f };
    D2D1_COLOR_F shc = ui_rgba(15, 23, 42, 0.16f);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &shc);
    (rt)->lpVtbl->FillRoundedRectangle(rt, &sh, (ID2D1Brush *)ctx->solidBrush);

    /* Emerald -> Sapphire Fintech Squircle */
    D2D1_ROUNDED_RECT rr = { { x, y, x + size, y + size }, size * 0.28f, size * 0.28f };
    ID2D1LinearGradientBrush *bg = d2d_make_linear_grad(
        rt, (D2D1_POINT_2F){ x, y }, (D2D1_POINT_2F){ x + size, y + size },
        ui_rgba(16, 185, 129, 1.0f), ui_rgba(37, 99, 235, 1.0f)
    );
    if (bg) {
        (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)bg);
        ID2D1LinearGradientBrush_Release(bg);
    }

    /* Top glass specular sheen */
    D2D1_ROUNDED_RECT sheen = { { x + size * 0.04f, y + size * 0.04f, x + size * 0.96f, y + size * 0.48f }, size * 0.24f, size * 0.24f };
    ID2D1LinearGradientBrush *sg = d2d_make_linear_grad(
        rt, (D2D1_POINT_2F){ x, y }, (D2D1_POINT_2F){ x, y + size * 0.48f },
        ui_rgba(255, 255, 255, 0.26f), ui_rgba(255, 255, 255, 0.0f)
    );
    if (sg) {
        (rt)->lpVtbl->FillRoundedRectangle(rt, &sheen, (ID2D1Brush *)sg);
        ID2D1LinearGradientBrush_Release(sg);
    }

    /* Subtle 1px rim */
    D2D1_COLOR_F rimC = ui_rgba(255, 255, 255, 0.42f);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &rimC);
    (rt)->lpVtbl->DrawRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush, size * 0.015f, NULL);

    /* Frosted Coin Circle */
    FLOAT cx = x + size * 0.50f, cy = y + size * 0.50f;
    D2D1_ELLIPSE coin = { { cx, cy }, size * 0.29f, size * 0.29f };
    D2D1_COLOR_F cFill = ui_rgba(255, 255, 255, 0.20f);
    D2D1_COLOR_F cRim  = ui_rgba(255, 255, 255, 0.92f);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &cFill);
    (rt)->lpVtbl->FillEllipse(rt, &coin, (ID2D1Brush *)ctx->solidBrush);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &cRim);
    (rt)->lpVtbl->DrawEllipse(rt, &coin, (ID2D1Brush *)ctx->solidBrush, size * 0.055f, NULL);

    /* Round cap stroke style */
    ID2D1StrokeStyle *rc = NULL;
    D2D1_STROKE_STYLE_PROPERTIES ssp = {
        D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
        D2D1_LINE_JOIN_ROUND, 10.0f, D2D1_DASH_STYLE_SOLID, 0.0f
    };
    ID2D1Factory_CreateStrokeStyle(ctx->factory, &ssp, NULL, 0, &rc);

    /* Rising Growth Horizon Arc */
    ID2D1PathGeometry *pg = NULL;
    ID2D1GeometrySink *sk = NULL;
    ID2D1Factory_CreatePathGeometry(ctx->factory, &pg);
    if (pg && SUCCEEDED(ID2D1PathGeometry_Open(pg, &sk))) {
        D2D1_POINT_2F pStart = { x + size * 0.20f, y + size * 0.64f };
        ID2D1GeometrySink_BeginFigure(sk, pStart, D2D1_FIGURE_BEGIN_HOLLOW);
        D2D1_BEZIER_SEGMENT bz = {
            { x + size * 0.44f, y + size * 0.58f },
            { x + size * 0.62f, y + size * 0.44f },
            { x + size * 0.80f, y + size * 0.28f }
        };
        ID2D1GeometrySink_AddBezier(sk, &bz);
        ID2D1GeometrySink_EndFigure(sk, D2D1_FIGURE_END_OPEN);
        ID2D1GeometrySink_Close(sk);
        ID2D1GeometrySink_Release(sk);

        D2D1_COLOR_F wc = ui_rgba(255, 255, 255, 0.98f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &wc);
        (rt)->lpVtbl->DrawGeometry(rt, (ID2D1Geometry *)pg, (ID2D1Brush *)ctx->solidBrush, size * 0.075f, rc);
        ID2D1PathGeometry_Release(pg);
    }
    if (rc) ID2D1StrokeStyle_Release(rc);

    /* Mint Peak Node */
    D2D1_ELLIPSE tip = { { x + size * 0.80f, y + size * 0.28f }, size * 0.065f, size * 0.065f };
    D2D1_COLOR_F tc = ui_rgba(167, 243, 208, 1.0f);
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &tc);
    (rt)->lpVtbl->FillEllipse(rt, &tip, (ID2D1Brush *)ctx->solidBrush);
}

/* ==================== 12 Minimalist Apple-Style Avatars ==================== */

void d2d_draw_avatar(D2DContext *ctx, FLOAT cx, FLOAT cy, FLOAT r,
                     int avatar_id, int theme_id, const char *first_name,
                     const char *last_name, FLOAT selectAnim) {
    static const D2D1_COLOR_F AV_TOP[MAX_AVATARS] = {
        { 0.23f, 0.51f, 0.96f, 1.0f }, /* 0: Sky Blue */
        { 0.06f, 0.72f, 0.51f, 1.0f }, /* 1: Mint Teal */
        { 0.49f, 0.35f, 0.96f, 1.0f }, /* 2: Lavender Indigo */
        { 0.93f, 0.38f, 0.55f, 1.0f }, /* 3: Coral Rose */
        { 0.14f, 0.70f, 0.85f, 1.0f }, /* 4: Aqua Cyan */
        { 0.10f, 0.65f, 0.45f, 1.0f }, /* 5: Sage Emerald */
        { 0.29f, 0.37f, 0.85f, 1.0f }, /* 6: Cobalt */
        { 0.94f, 0.55f, 0.22f, 1.0f }, /* 7: Warm Tangerine */
        { 0.30f, 0.36f, 0.48f, 1.0f }, /* 8: Graphite Slate */
        { 0.05f, 0.58f, 0.53f, 1.0f }, /* 9: Deep Teal */
        { 0.76f, 0.32f, 0.85f, 1.0f }, /* 10: Orchid */
        { 0.16f, 0.44f, 0.78f, 1.0f }  /* 11: Ocean */
    };
    static const D2D1_COLOR_F AV_BOT[MAX_AVATARS] = {
        { 0.12f, 0.35f, 0.82f, 1.0f },
        { 0.02f, 0.50f, 0.38f, 1.0f },
        { 0.34f, 0.20f, 0.78f, 1.0f },
        { 0.78f, 0.20f, 0.39f, 1.0f },
        { 0.05f, 0.48f, 0.68f, 1.0f },
        { 0.04f, 0.45f, 0.32f, 1.0f },
        { 0.18f, 0.22f, 0.68f, 1.0f },
        { 0.82f, 0.34f, 0.12f, 1.0f },
        { 0.14f, 0.18f, 0.26f, 1.0f },
        { 0.02f, 0.38f, 0.38f, 1.0f },
        { 0.54f, 0.18f, 0.68f, 1.0f },
        { 0.08f, 0.26f, 0.58f, 1.0f }
    };

    if (avatar_id < 0 || avatar_id >= MAX_AVATARS) avatar_id = 0;
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;

    if (selectAnim > 0.02f) {
        D2D1_ELLIPSE ring = { { cx, cy }, r + 3.5f * selectAnim, r + 3.5f * selectAnim };
        D2D1_COLOR_F rc = ui_theme_primary(theme_id, 0.85f * selectAnim);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &rc);
        (rt)->lpVtbl->DrawEllipse(rt, &ring, (ID2D1Brush *)ctx->solidBrush, 2.2f, NULL);
    }

    D2D1_ELLIPSE disc = { { cx, cy }, r, r };
    ID2D1LinearGradientBrush *bg = d2d_make_linear_grad(
        rt, (D2D1_POINT_2F){ cx - r, cy - r }, (D2D1_POINT_2F){ cx + r, cy + r },
        AV_TOP[avatar_id], AV_BOT[avatar_id]
    );
    if (bg) {
        (rt)->lpVtbl->FillEllipse(rt, &disc, (ID2D1Brush *)bg);
        ID2D1LinearGradientBrush_Release(bg);
    }

    D2D1_COLOR_F white = ui_rgba(255, 255, 255, 0.96f);
    D2D1_COLOR_F softW = ui_rgba(255, 255, 255, 0.35f);
    FLOAT sw = ui_clamp(r * 0.085f, 1.3f, 2.6f);

    switch (avatar_id) {
        case 0: { /* Initials */
            wchar_t init[4] = L"SW";
            if (first_name && first_name[0] != '\0') {
                wchar_t w1[24] = {0}, w2[24] = {0};
                MultiByteToWideChar(CP_UTF8, 0, first_name, -1, w1, 24);
                init[0] = towupper(w1[0]);
                init[1] = L'\0';
                if (last_name && last_name[0] != '\0') {
                    MultiByteToWideChar(CP_UTF8, 0, last_name, -1, w2, 24);
                    init[1] = towupper(w2[0]);
                    init[2] = L'\0';
                }
            }
            IDWriteTextFormat *tf = (r > 26.0f) ? ctx->fTitle : ctx->fBodyBold;
            D2D1_RECT_F tr = { cx - r, cy - r, cx + r, cy + r };
            d2d_draw_text(ctx, init, tr, tf, white, DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            break;
        }
        case 1: { /* Minimalist Portrait */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            D2D1_ELLIPSE hd = { { cx, cy - r * 0.18f }, r * 0.24f, r * 0.24f };
            (rt)->lpVtbl->FillEllipse(rt, &hd, (ID2D1Brush *)ctx->solidBrush);
            D2D1_ROUNDED_RECT sh = { { cx - r * 0.42f, cy + r * 0.14f, cx + r * 0.42f, cy + r * 0.56f }, r * 0.22f, r * 0.22f };
            (rt)->lpVtbl->FillRoundedRectangle(rt, &sh, (ID2D1Brush *)ctx->solidBrush);
            break;
        }
        case 2: { /* Minimalist Horizon Sun & Wave */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            D2D1_ELLIPSE sun = { { cx, cy - r * 0.16f }, r * 0.22f, r * 0.22f };
            (rt)->lpVtbl->FillEllipse(rt, &sun, (ID2D1Brush *)ctx->solidBrush);
            (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx - r * 0.46f, cy + r * 0.16f },
                                   (D2D1_POINT_2F){ cx + r * 0.46f, cy + r * 0.16f },
                                   (ID2D1Brush *)ctx->solidBrush, sw, NULL);
            (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx - r * 0.30f, cy + r * 0.34f },
                                   (D2D1_POINT_2F){ cx + r * 0.30f, cy + r * 0.34f },
                                   (ID2D1Brush *)ctx->solidBrush, sw, NULL);
            break;
        }
        case 3: { /* Minimalist Prism */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            ID2D1PathGeometry *pg = NULL; ID2D1GeometrySink *sk = NULL;
            ID2D1Factory_CreatePathGeometry(ctx->factory, &pg);
            if (pg && SUCCEEDED(ID2D1PathGeometry_Open(pg, &sk))) {
                D2D1_POINT_2F p0 = { cx, cy - r * 0.44f };
                D2D1_POINT_2F pts[2] = { { cx + r * 0.42f, cy + r * 0.32f }, { cx - r * 0.42f, cy + r * 0.32f } };
                ID2D1GeometrySink_BeginFigure(sk, p0, D2D1_FIGURE_BEGIN_HOLLOW);
                ID2D1GeometrySink_AddLines(sk, pts, 2);
                ID2D1GeometrySink_EndFigure(sk, D2D1_FIGURE_END_CLOSED);
                ID2D1GeometrySink_Close(sk); ID2D1GeometrySink_Release(sk);
                (rt)->lpVtbl->DrawGeometry(rt, (ID2D1Geometry *)pg, (ID2D1Brush *)ctx->solidBrush, sw, NULL);
                ID2D1PathGeometry_Release(pg);
            }
            break;
        }
        case 4: { /* Minimalist Card */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            D2D1_ROUNDED_RECT cr = { { cx - r * 0.44f, cy - r * 0.28f, cx + r * 0.44f, cy + r * 0.28f }, r * 0.12f, r * 0.12f };
            (rt)->lpVtbl->DrawRoundedRectangle(rt, &cr, (ID2D1Brush *)ctx->solidBrush, sw, NULL);
            (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx - r * 0.44f, cy - r * 0.06f },
                                   (D2D1_POINT_2F){ cx + r * 0.44f, cy - r * 0.06f },
                                   (ID2D1Brush *)ctx->solidBrush, sw, NULL);
            break;
        }
        case 5: { /* Minimalist Leaf Sprout */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx, cy + r * 0.40f },
                                   (D2D1_POINT_2F){ cx, cy - r * 0.24f },
                                   (ID2D1Brush *)ctx->solidBrush, sw, NULL);
            D2D1_ELLIPSE l1 = { { cx - r * 0.20f, cy - r * 0.14f }, r * 0.20f, r * 0.12f };
            D2D1_ELLIPSE l2 = { { cx + r * 0.20f, cy + r * 0.04f }, r * 0.20f, r * 0.12f };
            (rt)->lpVtbl->FillEllipse(rt, &l1, (ID2D1Brush *)ctx->solidBrush);
            (rt)->lpVtbl->FillEllipse(rt, &l2, (ID2D1Brush *)ctx->solidBrush);
            break;
        }
        case 6: { /* Minimalist Meridian Globe */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            D2D1_ELLIPSE g1 = { { cx, cy }, r * 0.42f, r * 0.42f };
            D2D1_ELLIPSE g2 = { { cx, cy }, r * 0.20f, r * 0.42f };
            (rt)->lpVtbl->DrawEllipse(rt, &g1, (ID2D1Brush *)ctx->solidBrush, sw, NULL);
            (rt)->lpVtbl->DrawEllipse(rt, &g2, (ID2D1Brush *)ctx->solidBrush, sw * 0.8f, NULL);
            (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx - r * 0.42f, cy },
                                   (D2D1_POINT_2F){ cx + r * 0.42f, cy },
                                   (ID2D1Brush *)ctx->solidBrush, sw * 0.8f, NULL);
            break;
        }
        case 7: { /* Minimalist Spark Starburst */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            ID2D1PathGeometry *pg = NULL; ID2D1GeometrySink *sk = NULL;
            ID2D1Factory_CreatePathGeometry(ctx->factory, &pg);
            if (pg && SUCCEEDED(ID2D1PathGeometry_Open(pg, &sk))) {
                D2D1_POINT_2F p0 = { cx, cy - r * 0.46f };
                D2D1_POINT_2F pts[7] = {
                    { cx + r * 0.12f, cy - r * 0.12f }, { cx + r * 0.46f, cy },
                    { cx + r * 0.12f, cy + r * 0.12f }, { cx, cy + r * 0.46f },
                    { cx - r * 0.12f, cy + r * 0.12f }, { cx - r * 0.46f, cy },
                    { cx - r * 0.12f, cy - r * 0.12f }
                };
                ID2D1GeometrySink_BeginFigure(sk, p0, D2D1_FIGURE_BEGIN_FILLED);
                ID2D1GeometrySink_AddLines(sk, pts, 7);
                ID2D1GeometrySink_EndFigure(sk, D2D1_FIGURE_END_CLOSED);
                ID2D1GeometrySink_Close(sk); ID2D1GeometrySink_Release(sk);
                (rt)->lpVtbl->FillGeometry(rt, (ID2D1Geometry *)pg, (ID2D1Brush *)ctx->solidBrush, NULL);
                ID2D1PathGeometry_Release(pg);
            }
            break;
        }
        case 8: { /* Minimalist Crescent & Dot */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            D2D1_ELLIPSE m1 = { { cx - r * 0.04f, cy }, r * 0.34f, r * 0.34f };
            (rt)->lpVtbl->FillEllipse(rt, &m1, (ID2D1Brush *)ctx->solidBrush);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &AV_BOT[avatar_id]);
            D2D1_ELLIPSE m2 = { { cx + r * 0.16f, cy - r * 0.08f }, r * 0.28f, r * 0.28f };
            (rt)->lpVtbl->FillEllipse(rt, &m2, (ID2D1Brush *)ctx->solidBrush);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            D2D1_ELLIPSE st = { { cx + r * 0.26f, cy - r * 0.26f }, r * 0.08f, r * 0.08f };
            (rt)->lpVtbl->FillEllipse(rt, &st, (ID2D1Brush *)ctx->solidBrush);
            break;
        }
        case 9: { /* Minimalist Summit Peaks */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            ID2D1PathGeometry *pg = NULL; ID2D1GeometrySink *sk = NULL;
            ID2D1Factory_CreatePathGeometry(ctx->factory, &pg);
            if (pg && SUCCEEDED(ID2D1PathGeometry_Open(pg, &sk))) {
                D2D1_POINT_2F p0 = { cx - r * 0.46f, cy + r * 0.28f };
                D2D1_POINT_2F pts[4] = {
                    { cx - r * 0.14f, cy - r * 0.28f },
                    { cx + r * 0.04f, cy + r * 0.04f },
                    { cx + r * 0.22f, cy - r * 0.18f },
                    { cx + r * 0.46f, cy + r * 0.28f }
                };
                ID2D1GeometrySink_BeginFigure(sk, p0, D2D1_FIGURE_BEGIN_HOLLOW);
                ID2D1GeometrySink_AddLines(sk, pts, 4);
                ID2D1GeometrySink_EndFigure(sk, D2D1_FIGURE_END_OPEN);
                ID2D1GeometrySink_Close(sk); ID2D1GeometrySink_Release(sk);
                (rt)->lpVtbl->DrawGeometry(rt, (ID2D1Geometry *)pg, (ID2D1Brush *)ctx->solidBrush, sw, NULL);
                ID2D1PathGeometry_Release(pg);
            }
            break;
        }
        case 10: { /* Minimalist Interlocking Loop */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
            D2D1_ELLIPSE c1 = { { cx - r * 0.16f, cy }, r * 0.24f, r * 0.24f };
            D2D1_ELLIPSE c2 = { { cx + r * 0.16f, cy }, r * 0.24f, r * 0.24f };
            (rt)->lpVtbl->DrawEllipse(rt, &c1, (ID2D1Brush *)ctx->solidBrush, sw, NULL);
            (rt)->lpVtbl->DrawEllipse(rt, &c2, (ID2D1Brush *)ctx->solidBrush, sw, NULL);
            break;
        }
        default: { /* Minimalist Facet Diamond */
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &softW);
            D2D1_POINT_2F dm[4] = {
                { cx, cy - r * 0.42f }, { cx + r * 0.40f, cy },
                { cx, cy + r * 0.42f }, { cx - r * 0.40f, cy }
            };
            ID2D1PathGeometry *pg = NULL; ID2D1GeometrySink *sk = NULL;
            ID2D1Factory_CreatePathGeometry(ctx->factory, &pg);
            if (pg && SUCCEEDED(ID2D1PathGeometry_Open(pg, &sk))) {
                ID2D1GeometrySink_BeginFigure(sk, dm[0], D2D1_FIGURE_BEGIN_FILLED);
                ID2D1GeometrySink_AddLines(sk, dm + 1, 3);
                ID2D1GeometrySink_EndFigure(sk, D2D1_FIGURE_END_CLOSED);
                ID2D1GeometrySink_Close(sk); ID2D1GeometrySink_Release(sk);
                (rt)->lpVtbl->FillGeometry(rt, (ID2D1Geometry *)pg, (ID2D1Brush *)ctx->solidBrush, NULL);
                ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &white);
                (rt)->lpVtbl->DrawGeometry(rt, (ID2D1Geometry *)pg, (ID2D1Brush *)ctx->solidBrush, sw * 0.85f, NULL);
                ID2D1PathGeometry_Release(pg);
            }
            break;
        }
    }
}

void d2d_draw_nav_icon(D2DContext *ctx, int nav_idx, FLOAT cx, FLOAT cy, FLOAT size, D2D1_COLOR_F col) {
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &col);
    FLOAT r = size * 0.5f;

    if (nav_idx == 0) {
        D2D1_ROUNDED_RECT r1 = { { cx - r, cy - r, cx - 1.5f, cy - 1.5f }, 2.0f, 2.0f };
        D2D1_ROUNDED_RECT r2 = { { cx + 1.5f, cy - r, cx + r, cy - 1.5f }, 2.0f, 2.0f };
        D2D1_ROUNDED_RECT r3 = { { cx - r, cy + 1.5f, cx - 1.5f, cy + r }, 2.0f, 2.0f };
        D2D1_ROUNDED_RECT r4 = { { cx + 1.5f, cy + 1.5f, cx + r, cy + r }, 2.0f, 2.0f };
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &r1, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &r2, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &r3, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &r4, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
    } else if (nav_idx == 1) {
        for (int i = -1; i <= 1; i++) {
            FLOAT y = cy + i * (r * 0.58f);
            (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx - r, y },
                                   (D2D1_POINT_2F){ cx + r, y },
                                   (ID2D1Brush *)ctx->solidBrush, 1.6f, NULL);
        }
    } else if (nav_idx == 2) {
        D2D1_ROUNDED_RECT b1 = { { cx - r, cy, cx - r * 0.45f, cy + r }, 1.5f, 1.5f };
        D2D1_ROUNDED_RECT b2 = { { cx - r * 0.25f, cy - r * 0.8f, cx + r * 0.25f, cy + r }, 1.5f, 1.5f };
        D2D1_ROUNDED_RECT b3 = { { cx + r * 0.45f, cy - r * 0.3f, cx + r, cy + r }, 1.5f, 1.5f };
        (rt)->lpVtbl->FillRoundedRectangle(rt, &b1, (ID2D1Brush *)ctx->solidBrush);
        (rt)->lpVtbl->FillRoundedRectangle(rt, &b2, (ID2D1Brush *)ctx->solidBrush);
        (rt)->lpVtbl->FillRoundedRectangle(rt, &b3, (ID2D1Brush *)ctx->solidBrush);
    } else {
        D2D1_ELLIPSE head = { { cx, cy - r * 0.34f }, r * 0.36f, r * 0.36f };
        D2D1_ROUNDED_RECT body = { { cx - r * 0.7f, cy + r * 0.16f, cx + r * 0.7f, cy + r * 0.86f }, 4.0f, 4.0f };
        (rt)->lpVtbl->DrawEllipse(rt, &head, (ID2D1Brush *)ctx->solidBrush, 1.6f, NULL);
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &body, (ID2D1Brush *)ctx->solidBrush, 1.6f, NULL);
    }
}

void d2d_draw_cat_icon(D2DContext *ctx, const char *cat, FLOAT cx, FLOAT cy, FLOAT size, D2D1_COLOR_F col) {
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &col);
    FLOAT r = size * 0.44f;

    if (_stricmp(cat, "Food") == 0) {
        D2D1_ELLIPSE bowl = { { cx, cy + r * 0.1f }, r, r * 0.7f };
        (rt)->lpVtbl->DrawEllipse(rt, &bowl, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
    } else if (_stricmp(cat, "Transport") == 0) {
        D2D1_ROUNDED_RECT cab = { { cx - r, cy - r * 0.6f, cx + r, cy + r * 0.5f }, 3.0f, 3.0f };
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &cab, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
        D2D1_ELLIPSE w1 = { { cx - r * 0.55f, cy + r * 0.7f }, 2.0f, 2.0f };
        D2D1_ELLIPSE w2 = { { cx + r * 0.55f, cy + r * 0.7f }, 2.0f, 2.0f };
        (rt)->lpVtbl->FillEllipse(rt, &w1, (ID2D1Brush *)ctx->solidBrush);
        (rt)->lpVtbl->FillEllipse(rt, &w2, (ID2D1Brush *)ctx->solidBrush);
    } else if (_stricmp(cat, "Shopping") == 0) {
        D2D1_ROUNDED_RECT bag = { { cx - r * 0.8f, cy - r * 0.3f, cx + r * 0.8f, cy + r * 0.9f }, 2.5f, 2.5f };
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &bag, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
        D2D1_ELLIPSE hdl = { { cx, cy - r * 0.45f }, r * 0.42f, r * 0.42f };
        (rt)->lpVtbl->DrawEllipse(rt, &hdl, (ID2D1Brush *)ctx->solidBrush, 1.4f, NULL);
    } else if (_stricmp(cat, "Education") == 0) {
        D2D1_ROUNDED_RECT bk = { { cx - r * 0.8f, cy - r * 0.8f, cx + r * 0.8f, cy + r * 0.8f }, 2.0f, 2.0f };
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &bk, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
        (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx, cy - r * 0.8f }, (D2D1_POINT_2F){ cx, cy + r * 0.8f },
                               (ID2D1Brush *)ctx->solidBrush, 1.2f, NULL);
    } else if (_stricmp(cat, "Entertainment") == 0) {
        ID2D1PathGeometry *pg = NULL; ID2D1GeometrySink *sk = NULL;
        ID2D1Factory_CreatePathGeometry(ctx->factory, &pg);
        if (pg && SUCCEEDED(ID2D1PathGeometry_Open(pg, &sk))) {
            D2D1_POINT_2F p0 = { cx - r * 0.5f, cy - r * 0.7f };
            D2D1_POINT_2F pts[2] = { { cx + r * 0.8f, cy }, { cx - r * 0.5f, cy + r * 0.7f } };
            ID2D1GeometrySink_BeginFigure(sk, p0, D2D1_FIGURE_BEGIN_FILLED);
            ID2D1GeometrySink_AddLines(sk, pts, 2);
            ID2D1GeometrySink_EndFigure(sk, D2D1_FIGURE_END_CLOSED);
            ID2D1GeometrySink_Close(sk); ID2D1GeometrySink_Release(sk);
            (rt)->lpVtbl->FillGeometry(rt, (ID2D1Geometry *)pg, (ID2D1Brush *)ctx->solidBrush, NULL);
            ID2D1PathGeometry_Release(pg);
        }
    } else if (_stricmp(cat, "Subscriptions") == 0) {
        D2D1_ROUNDED_RECT crd = { { cx - r, cy - r * 0.65f, cx + r, cy + r * 0.65f }, 2.5f, 2.5f };
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &crd, (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
        (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx - r, cy - r * 0.15f }, (D2D1_POINT_2F){ cx + r, cy - r * 0.15f },
                               (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
    } else {
        D2D1_ELLIPSE dot = { { cx, cy }, r * 0.55f, r * 0.55f };
        (rt)->lpVtbl->FillEllipse(rt, &dot, (ID2D1Brush *)ctx->solidBrush);
    }
}

/* ==================== Animated Donut Ring Chart ==================== */

static void draw_donut_arc(D2DContext *ctx, FLOAT cx, FLOAT cy, FLOAT outerR, FLOAT innerR,
                           FLOAT startDeg, FLOAT sweepDeg, D2D1_COLOR_F col) {
    if (sweepDeg <= 0.4f) return;
    if (sweepDeg >= 359.8f) sweepDeg = 359.8f;

    FLOAT a0 = startDeg * (FLOAT)(M_PI / 180.0);
    FLOAT a1 = (startDeg + sweepDeg) * (FLOAT)(M_PI / 180.0);
    int largeArc = (sweepDeg > 180.0f) ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL;

    D2D1_POINT_2F pOut0 = { cx + outerR * cosf(a0), cy + outerR * sinf(a0) };
    D2D1_POINT_2F pOut1 = { cx + outerR * cosf(a1), cy + outerR * sinf(a1) };
    D2D1_POINT_2F pIn1  = { cx + innerR * cosf(a1), cy + innerR * sinf(a1) };
    D2D1_POINT_2F pIn0  = { cx + innerR * cosf(a0), cy + innerR * sinf(a0) };

    ID2D1PathGeometry *pg = NULL;
    ID2D1GeometrySink *sink = NULL;
    ID2D1Factory_CreatePathGeometry(ctx->factory, &pg);
    if (!pg) return;
    if (SUCCEEDED(ID2D1PathGeometry_Open(pg, &sink))) {
        ID2D1GeometrySink_BeginFigure(sink, pOut0, D2D1_FIGURE_BEGIN_FILLED);
        D2D1_ARC_SEGMENT arcOut = { pOut1, { outerR, outerR }, 0.0f, D2D1_SWEEP_DIRECTION_CLOCKWISE, (D2D1_ARC_SIZE)largeArc };
        ID2D1GeometrySink_AddArc(sink, &arcOut);
        ID2D1GeometrySink_AddLine(sink, pIn1);
        D2D1_ARC_SEGMENT arcIn  = { pIn0,  { innerR, innerR }, 0.0f, D2D1_SWEEP_DIRECTION_COUNTER_CLOCKWISE, (D2D1_ARC_SIZE)largeArc };
        ID2D1GeometrySink_AddArc(sink, &arcIn);
        ID2D1GeometrySink_EndFigure(sink, D2D1_FIGURE_END_CLOSED);
        ID2D1GeometrySink_Close(sink);
        ID2D1GeometrySink_Release(sink);

        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &col);
        (ctx->rt)->lpVtbl->Base.FillGeometry(
            (ID2D1RenderTarget *)ctx->rt, (ID2D1Geometry *)pg,
            (ID2D1Brush *)ctx->solidBrush, NULL
        );
    }
    ID2D1PathGeometry_Release(pg);
}

void d2d_draw_donut_chart(D2DContext *ctx, FLOAT cx, FLOAT cy, FLOAT outerR, FLOAT innerR,
                          const SpendingAnalytics *a, FLOAT sweepAnim, int hoverSlice,
                          int theme_id) {
    draw_donut_arc(ctx, cx, cy, outerR, innerR, -90.0f, 359.5f, ui_rgba(15, 23, 42, 0.06f));

    if (a->total_spent > 0.0f) {
        FLOAT angle = -90.0f;
        for (int i = 0; i < a->category_count; i++) {
            if (a->categories[i].total <= 0.0f) continue;
            FLOAT fullSweep = (a->categories[i].percentage / 100.0f) * 360.0f;
            FLOAT sweep = fullSweep * sweepAnim;
            FLOAT gap = (fullSweep > 6.0f) ? 2.5f : 0.4f;
            FLOAT rOut = (hoverSlice == i) ? outerR + 5.0f : outerR;
            D2D1_COLOR_F c = ui_cat_color(a->categories[i].category, (hoverSlice == i) ? 1.0f : 0.92f);
            draw_donut_arc(ctx, cx, cy, rOut, innerR, angle + gap * 0.5f,
                           (sweep > gap) ? (sweep - gap) : sweep, c);
            angle += sweep;
        }
    }

    wchar_t wTop[32], wBot[32];
    if (hoverSlice >= 0 && hoverSlice < a->category_count && a->categories[hoverSlice].total > 0.0f) {
        MultiByteToWideChar(CP_UTF8, 0, a->categories[hoverSlice].category, -1, wBot, 32);
        swprintf(wTop, 32, L"%.1f%%", a->categories[hoverSlice].percentage);
    } else if (!a->allowance_set) {
        wcscpy(wTop, L"--");
        wcscpy(wBot, L"No Allowance");
    } else {
        swprintf(wTop, 32, L"%.0f%%", a->budget_used_pct * sweepAnim);
        wcscpy(wBot, L"Used");
    }

    D2D1_RECT_F rTop = { cx - innerR, cy - 22.0f, cx + innerR, cy + 6.0f };
    D2D1_RECT_F rBot = { cx - innerR, cy + 4.0f,  cx + innerR, cy + 26.0f };
    d2d_draw_text(ctx, wTop, rTop, ctx->fTitle,
                  (hoverSlice >= 0) ? ui_theme_primary(theme_id, 1.0f) : ui_rgba(15, 23, 42, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    d2d_draw_text(ctx, wBot, rBot, ctx->fSmall, ui_rgba(100, 116, 139, 1.0f),
                  DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

/* ==================== Custom Light Glass Widgets ==================== */

void ui_input_init(GlassInput *in, const wchar_t *placeholder, int maxLen, int numericOnly) {
    memset(in, 0, sizeof(GlassInput));
    if (placeholder) wcsncpy(in->placeholder, placeholder, 63);
    in->maxLen = (maxLen > 0 && maxLen < 127) ? maxLen : 120;
    in->numericOnly = numericOnly;
}

void ui_input_set_utf8(GlassInput *in, const char *utf8) {
    if (!utf8) { in->text[0] = L'\0'; in->cursor = 0; in->selAll = 0; return; }
    MultiByteToWideChar(CP_UTF8, 0, utf8, -1, in->text, in->maxLen + 1);
    in->text[in->maxLen] = L'\0';
    in->cursor = (int)wcslen(in->text);
    in->selAll = 0;
}

void ui_input_get_utf8(const GlassInput *in, char *out, int outBytes) {
    if (!out || outBytes <= 0) return;
    WideCharToMultiByte(CP_UTF8, 0, in->text, -1, out, outBytes, NULL, NULL);
    out[outBytes - 1] = '\0';
}

static int is_allowed_char(const GlassInput *in, wchar_t ch) {
    if (ch < 32) return 0;
    if (in->numericOnly) return (iswdigit(ch) || ch == L'.');
    return 1;
}

int ui_input_handle_key(GlassInput *in, HWND hwnd, UINT msg, WPARAM wp) {
    if (!in->focused) return 0;
    int len = (int)wcslen(in->text);

    if (msg == WM_KEYDOWN) {
        int ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        if (ctrl && (wp == 'A' || wp == 'a')) { in->selAll = (len > 0); in->cursor = len; return 1; }
        if (ctrl && (wp == 'C' || wp == 'c') && len > 0) {
            if (OpenClipboard(hwnd)) {
                EmptyClipboard();
                HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, (len + 1) * sizeof(wchar_t));
                if (hg) {
                    wchar_t *dst = (wchar_t *)GlobalLock(hg);
                    wcscpy(dst, in->text);
                    GlobalUnlock(hg);
                    SetClipboardData(CF_UNICODETEXT, hg);
                }
                CloseClipboard();
            }
            return 1;
        }
        if (ctrl && (wp == 'V' || wp == 'v')) {
            if (OpenClipboard(hwnd)) {
                HANDLE hData = GetClipboardData(CF_UNICODETEXT);
                if (hData) {
                    wchar_t *clip = (wchar_t *)GlobalLock(hData);
                    if (clip) {
                        if (in->selAll) { in->text[0] = L'\0'; in->cursor = 0; in->selAll = 0; len = 0; }
                        for (int i = 0; clip[i] && len < in->maxLen; i++) {
                            if (is_allowed_char(in, clip[i])) {
                                memmove(&in->text[in->cursor + 1], &in->text[in->cursor],
                                        (len - in->cursor + 1) * sizeof(wchar_t));
                                in->text[in->cursor++] = clip[i];
                                len++;
                            }
                        }
                        GlobalUnlock(hData);
                    }
                }
                CloseClipboard();
            }
            return 2;
        }
        if (wp == VK_LEFT)  { in->selAll = 0; if (in->cursor > 0) in->cursor--; return 1; }
        if (wp == VK_RIGHT) { in->selAll = 0; if (in->cursor < len) in->cursor++; return 1; }
        if (wp == VK_HOME)  { in->selAll = 0; in->cursor = 0; return 1; }
        if (wp == VK_END)   { in->selAll = 0; in->cursor = len; return 1; }
        if (wp == VK_DELETE && (in->selAll || in->cursor < len)) {
            if (in->selAll) { in->text[0] = L'\0'; in->cursor = 0; in->selAll = 0; }
            else { memmove(&in->text[in->cursor], &in->text[in->cursor + 1], (len - in->cursor) * sizeof(wchar_t)); }
            return 2;
        }
    } else if (msg == WM_CHAR) {
        wchar_t ch = (wchar_t)wp;
        if (ch == L'\b') {
            if (in->selAll) { in->text[0] = L'\0'; in->cursor = 0; in->selAll = 0; return 2; }
            if (in->cursor > 0) {
                memmove(&in->text[in->cursor - 1], &in->text[in->cursor], (len - in->cursor + 1) * sizeof(wchar_t));
                in->cursor--;
                return 2;
            }
            return 1;
        }
        if (is_allowed_char(in, ch)) {
            if (in->selAll) { in->text[0] = L'\0'; in->cursor = 0; in->selAll = 0; len = 0; }
            if (len < in->maxLen) {
                memmove(&in->text[in->cursor + 1], &in->text[in->cursor], (len - in->cursor + 1) * sizeof(wchar_t));
                in->text[in->cursor++] = ch;
                return 2;
            }
        }
    }
    return 0;
}

void d2d_draw_glass_input(D2DContext *ctx, const GlassInput *in, int theme_id, ULONGLONG nowMs) {
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;
    D2D1_ROUNDED_RECT rr = { in->rect, 11.0f, 11.0f };

    D2D1_COLOR_F bg = ui_rgba(255, 255, 255, ui_lerp(0.62f, 0.88f, ui_clamp(in->focusAnim + in->hoverAnim * 0.4f, 0, 1)));
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bg);
    (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush);

    if (in->focusAnim > 0.02f) {
        D2D1_ROUNDED_RECT glow = {
            { in->rect.left - 2.0f, in->rect.top - 2.0f, in->rect.right + 2.0f, in->rect.bottom + 2.0f },
            13.0f, 13.0f
        };
        D2D1_COLOR_F gc = ui_theme_primary(theme_id, 0.22f * in->focusAnim);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &gc);
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &glow, (ID2D1Brush *)ctx->solidBrush, 3.0f, NULL);
    }

    D2D1_COLOR_F rim = (in->focusAnim > 0.05f)
        ? ui_theme_primary(theme_id, ui_lerp(0.25f, 0.90f, in->focusAnim))
        : ui_rgba(15, 23, 42, ui_lerp(0.10f, 0.22f, in->hoverAnim));
    ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &rim);
    (rt)->lpVtbl->DrawRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush, 1.15f, NULL);

    D2D1_RECT_F tr = { in->rect.left + 13.0f, in->rect.top, in->rect.right - 13.0f, in->rect.bottom };
    int hasText = (in->text[0] != L'\0');

    if (in->selAll && hasText && in->focused) {
        FLOAT tw = d2d_measure_text_width(ctx, in->text, ctx->fBody);
        FLOAT maxW = tr.right - tr.left;
        if (tw > maxW) tw = maxW;
        D2D1_ROUNDED_RECT selR = { { tr.left - 2.0f, tr.top + 7.0f, tr.left + tw + 2.0f, tr.bottom - 7.0f }, 4.0f, 4.0f };
        D2D1_COLOR_F sc = ui_theme_primary(theme_id, 0.20f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &sc);
        (rt)->lpVtbl->FillRoundedRectangle(rt, &selR, (ID2D1Brush *)ctx->solidBrush);
    }

    if (hasText) {
        d2d_draw_text(ctx, in->text, tr, ctx->fBody, ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    } else {
        d2d_draw_text(ctx, in->placeholder, tr, ctx->fBody, ui_rgba(100, 116, 139, 0.75f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    }

    if (in->focused && ((nowMs / 530) % 2 == 0)) {
        wchar_t prefix[128];
        int cPos = in->cursor;
        if (cPos > (int)wcslen(in->text)) cPos = (int)wcslen(in->text);
        wcsncpy(prefix, in->text, (size_t)cPos);
        prefix[cPos] = L'\0';
        FLOAT cx = tr.left + d2d_measure_text_width(ctx, prefix, ctx->fBody);
        if (cx > tr.right) cx = tr.right;
        D2D1_COLOR_F cc = ui_theme_primary(theme_id, 1.0f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &cc);
        (rt)->lpVtbl->DrawLine(
            rt, (D2D1_POINT_2F){ cx, tr.top + 8.0f },
            (D2D1_POINT_2F){ cx, tr.bottom - 8.0f },
            (ID2D1Brush *)ctx->solidBrush, 1.6f, NULL
        );
    }
}

void d2d_draw_glass_button(D2DContext *ctx, const GlassButton *btn, int theme_id) {
    if (!btn->visible) return;
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;

    FLOAT lift = btn->hoverAnim * 1.3f - btn->pressAnim * 1.5f;
    D2D1_RECT_F r = {
        btn->rect.left, btn->rect.top - lift,
        btn->rect.right, btn->rect.bottom - lift
    };
    FLOAT radius = (r.bottom - r.top) * 0.30f;
    if (radius > 13.0f) radius = 13.0f;
    D2D1_ROUNDED_RECT rr = { r, radius, radius };

    D2D1_COLOR_F txtCol = ui_rgba(15, 23, 42, 1.0f);

    if (btn->kind == GB_PRIMARY) {
        if (btn->hoverAnim > 0.05f) {
            D2D1_ROUNDED_RECT gr = { { r.left - 2, r.top - 1, r.right + 2, r.bottom + 3 }, radius + 2, radius + 2 };
            D2D1_COLOR_F gc = ui_theme_primary(theme_id, 0.20f * btn->hoverAnim);
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &gc);
            (rt)->lpVtbl->FillRoundedRectangle(rt, &gr, (ID2D1Brush *)ctx->solidBrush);
        }
        ID2D1LinearGradientBrush *grad = d2d_make_linear_grad(
            rt, (D2D1_POINT_2F){ r.left, r.top }, (D2D1_POINT_2F){ r.right, r.bottom },
            ui_theme_light(theme_id, 1.0f), ui_theme_dark(theme_id, 1.0f)
        );
        if (grad) {
            (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)grad);
            ID2D1LinearGradientBrush_Release(grad);
        }
        txtCol = ui_rgba(255, 255, 255, 1.0f);
    } else if (btn->kind == GB_DANGER) {
        D2D1_COLOR_F bg = ui_rgba(239, 68, 68, ui_lerp(0.10f, 0.18f, btn->hoverAnim));
        D2D1_COLOR_F bd = ui_rgba(220, 38, 38, ui_lerp(0.30f, 0.60f, btn->hoverAnim));
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bg);
        (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bd);
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);
        txtCol = ui_rgba(185, 28, 28, 1.0f);
    } else if (btn->kind == GB_SUCCESS) {
        D2D1_COLOR_F bg = ui_rgba(16, 185, 129, ui_lerp(0.14f, 0.22f, btn->hoverAnim));
        D2D1_COLOR_F bd = ui_rgba(5, 150, 105, ui_lerp(0.32f, 0.65f, btn->hoverAnim));
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bg);
        (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bd);
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);
        txtCol = ui_rgba(4, 120, 87, 1.0f);
    } else {
        FLOAT a = (btn->kind == GB_GHOST) ? ui_lerp(0.0f, 0.45f, btn->hoverAnim) : ui_lerp(0.55f, 0.85f, btn->hoverAnim);
        D2D1_COLOR_F bg = ui_rgba(255, 255, 255, a);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bg);
        (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush);
        if (btn->kind != GB_GHOST || btn->hoverAnim > 0.05f) {
            D2D1_COLOR_F bd = ui_rgba(15, 23, 42, ui_lerp(0.10f, 0.22f, btn->hoverAnim));
            ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bd);
            (rt)->lpVtbl->DrawRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush, 1.0f, NULL);
        }
        txtCol = ui_rgba(15, 23, 42, 0.92f);
    }

    d2d_draw_text(ctx, btn->label, r, ctx->fBodyBold, txtCol,
                  DWRITE_TEXT_ALIGNMENT_CENTER, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
}

D2D1_RECT_F ui_dropdown_menu_rect(const GlassDropdown *dd) {
    FLOAT itemH = 30.0f;
    int maxShow = (dd->count > 7) ? 7 : dd->count;
    FLOAT mh = maxShow * itemH + 10.0f;
    D2D1_RECT_F mr = {
        dd->rect.left, dd->rect.bottom + 6.0f,
        dd->rect.right, dd->rect.bottom + 6.0f + mh
    };
    return mr;
}

void d2d_draw_glass_dropdown(D2DContext *ctx, const GlassDropdown *dd, int theme_id, int drawMenuOnly) {
    ID2D1RenderTarget *rt = (ID2D1RenderTarget *)ctx->rt;

    if (!drawMenuOnly) {
        D2D1_ROUNDED_RECT rr = { dd->rect, 11.0f, 11.0f };
        D2D1_COLOR_F bg = ui_rgba(255, 255, 255, ui_lerp(0.62f, 0.88f, ui_clamp(dd->hoverAnim + dd->openAnim * 0.5f, 0, 1)));
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &bg);
        (rt)->lpVtbl->FillRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush);

        D2D1_COLOR_F rim = dd->open
            ? ui_theme_primary(theme_id, 0.85f)
            : ui_rgba(15, 23, 42, ui_lerp(0.10f, 0.22f, dd->hoverAnim));
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &rim);
        (rt)->lpVtbl->DrawRoundedRectangle(rt, &rr, (ID2D1Brush *)ctx->solidBrush, 1.1f, NULL);

        const wchar_t *selTxt = (dd->selected >= 0 && dd->selected < dd->count) ? dd->items[dd->selected] : L"";
        D2D1_RECT_F tr = { dd->rect.left + 13.0f, dd->rect.top, dd->rect.right - 28.0f, dd->rect.bottom };
        d2d_draw_text(ctx, selTxt, tr, ctx->fBody, ui_rgba(15, 23, 42, 1.0f),
                      DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);

        FLOAT cx = dd->rect.right - 16.0f;
        FLOAT cy = (dd->rect.top + dd->rect.bottom) * 0.5f;
        D2D1_COLOR_F chev = ui_rgba(100, 116, 139, 0.95f);
        ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &chev);
        (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx - 4, cy - 2 }, (D2D1_POINT_2F){ cx, cy + 2 },
                               (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
        (rt)->lpVtbl->DrawLine(rt, (D2D1_POINT_2F){ cx, cy + 2 }, (D2D1_POINT_2F){ cx + 4, cy - 2 },
                               (ID2D1Brush *)ctx->solidBrush, 1.5f, NULL);
    }

    if (drawMenuOnly && dd->openAnim > 0.02f) {
        D2D1_RECT_F mr = ui_dropdown_menu_rect(dd);
        FLOAT fullH = mr.bottom - mr.top;
        mr.bottom = mr.top + fullH * ui_ease_out(dd->openAnim);

        d2d_draw_glass_panel(ctx, mr, 13.0f, 0.92f, ui_theme_primary(theme_id, 1.0f), 0.25f);

        FLOAT itemH = 30.0f;
        int startIdx = 0;
        if (dd->count > 7 && dd->selected >= 5) {
            startIdx = dd->selected - 3;
            if (startIdx > dd->count - 7) startIdx = dd->count - 7;
        }
        int endIdx = (dd->count - startIdx > 7) ? (startIdx + 7) : dd->count;

        for (int i = startIdx; i < endIdx; i++) {
            FLOAT iy = mr.top + 5.0f + (i - startIdx) * itemH;
            if (iy + itemH > mr.bottom) break;
            D2D1_RECT_F ir = { mr.left + 5.0f, iy, mr.right - 5.0f, iy + itemH };
            if (i == dd->hoverIdx || i == dd->selected) {
                D2D1_ROUNDED_RECT hrr = { ir, 8.0f, 8.0f };
                D2D1_COLOR_F hc = (i == dd->selected)
                    ? ui_theme_primary(theme_id, 0.14f)
                    : ui_rgba(15, 23, 42, 0.06f);
                ID2D1SolidColorBrush_SetColor(ctx->solidBrush, &hc);
                (rt)->lpVtbl->FillRoundedRectangle(rt, &hrr, (ID2D1Brush *)ctx->solidBrush);
            }
            D2D1_RECT_F itr = { ir.left + 10.0f, ir.top, ir.right - 10.0f, ir.bottom };
            d2d_draw_text(ctx, dd->items[i], itr, (i == dd->selected) ? ctx->fBodyBold : ctx->fBody,
                          (i == dd->selected) ? ui_theme_primary(theme_id, 1.0f) : ui_rgba(15, 23, 42, 0.92f),
                          DWRITE_TEXT_ALIGNMENT_LEADING, DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }
}
