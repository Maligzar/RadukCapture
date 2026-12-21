#pragma once
// ============================================================
// SkySceneD2D.h -- phase 213.0: draws sky/SkyScene.h's list with Direct2D
//
// The scene decides how the wall map looks; this only draws it. Each glyph
// part is built once as a path geometry in its unit box and drawn through
// a transform (scale, heading, place), so forty aircraft cost forty fills,
// not forty geometries a second. One solid brush is recoloured per item.
// Every colour goes through Theme::NVf, so night vision turns the whole
// view red like the rest of the app.
//
// Owned by gui/SkyMapWindow.h, released with its render target.
// ============================================================

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <string>
#include <vector>

#include "BundledFonts.h"
#include "Theme.h"
#include "../sky/SkyScene.h"

namespace raduk::gui {

class SkySceneD2D {
public:
    SkySceneD2D() = default;
    ~SkySceneD2D() { Release(); }
    SkySceneD2D(const SkySceneD2D&) = delete;
    SkySceneD2D& operator=(const SkySceneD2D&) = delete;

    void Release() {
        for (auto& k : m_geo) for (auto*& g : k) if (g) { g->Release(); g = nullptr; }
        if (m_dash)    { m_dash->Release();    m_dash = nullptr; }
        if (m_sky)     { m_sky->Release();     m_sky = nullptr; }
        if (m_brush)   { m_brush->Release();   m_brush = nullptr; }
        if (m_factory) { m_factory->Release(); m_factory = nullptr; }
        ReleaseFonts();
        m_rt = nullptr;
    }

    // Draws items on rt, whose transform is already the map's (under its
    // caption). skyCx/Cy/R: the horizon circle, for items clipped to it.
    void Draw(ID2D1RenderTarget* rt, IDWriteFactory* dw, const std::vector<raduk::sky::scene::Item>& items,
              float fontPx, float skyCx, float skyCy, float skyR) {
        using raduk::sky::scene::Item;
        if (!rt || items.empty()) return;
        if (rt != m_rt) { Release(); m_rt = rt; }
        if (!m_factory) rt->GetFactory(&m_factory);
        if (!m_factory) return;
        if (!m_brush) rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0, 0), &m_brush);
        if (!m_brush) return;
        if (!m_dash) {
            const D2D1_STROKE_STYLE_PROPERTIES p = D2D1::StrokeStyleProperties(
                D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_LINE_JOIN_MITER,
                10.0f, D2D1_DASH_STYLE_DASH, 0.0f);
            m_factory->CreateStrokeStyle(p, nullptr, 0, &m_dash);
        }
        if (dw && (fontPx != m_fontPx || !m_fmt[0])) MakeFonts(dw, fontPx);
        if (m_sky && (m_skyCx != skyCx || m_skyCy != skyCy || m_skyR != skyR)) { m_sky->Release(); m_sky = nullptr; }
        if (!m_sky) {
            m_factory->CreateEllipseGeometry(D2D1::Ellipse(D2D1::Point2F(skyCx, skyCy), skyR, skyR), &m_sky);
            m_skyCx = skyCx; m_skyCy = skyCy; m_skyR = skyR;
        }
        D2D1::Matrix3x2F base;
        rt->GetTransform(&base);

        for (const auto& it : items) {
            switch (it.type) {
            case Item::Type::Radial:  DrawRadial(rt, it); break;
            case Item::Type::Circle: {
                SetColour(it.c);
                const auto e = D2D1::Ellipse(D2D1::Point2F(it.x, it.y), it.r, it.r);
                if (it.fill) rt->FillEllipse(e, m_brush);
                else         rt->DrawEllipse(e, m_brush, it.w, it.dashed ? m_dash : nullptr);
                break;
            }
            case Item::Type::Line:
                SetColour(it.c);
                rt->DrawLine(D2D1::Point2F(it.x, it.y), D2D1::Point2F(it.x2, it.y2), m_brush, it.w,
                             it.dashed ? m_dash : nullptr);
                break;
            case Item::Type::Panel: {
                const auto rr = D2D1::RoundedRect(D2D1::RectF(it.x, it.y, it.x + it.x2, it.y + it.y2), it.r, it.r);
                SetColour(it.c);    rt->FillRoundedRectangle(rr, m_brush);
                SetColour(it.body); rt->DrawRoundedRectangle(rr, m_brush, it.w);
                break;
            }
            case Item::Type::Text:  DrawLabelText(rt, it); break;
            case Item::Type::Glyph: DrawGlyph(rt, it, base); break;
            }
        }
        rt->SetTransform(base);
    }

private:
    static constexpr int kKinds = 6, kParts = 12;

    void SetColour(const raduk::sky::scene::Rgba& c) {
        m_brush->SetColor(Theme::NVf(D2D1::ColorF(c.r, c.g, c.b, c.a)));
    }

    void DrawRadial(ID2D1RenderTarget* rt, const raduk::sky::scene::Item& it) {
        if (it.stops.size() < 2) return;
        D2D1_GRADIENT_STOP st[8];
        UINT32 n = 0;
        for (const auto& s : it.stops) {
            if (n >= 8) break;
            st[n].position = s.pos;
            st[n].color = Theme::NVf(D2D1::ColorF(s.c.r, s.c.g, s.c.b, s.c.a));
            ++n;
        }
        ID2D1GradientStopCollection* coll = nullptr;
        rt->CreateGradientStopCollection(st, n, &coll);
        if (!coll) return;
        ID2D1RadialGradientBrush* br = nullptr;
        rt->CreateRadialGradientBrush(
            D2D1::RadialGradientBrushProperties(D2D1::Point2F(it.x, it.y), D2D1::Point2F(0, 0), it.r, it.r), coll, &br);
        coll->Release();
        if (!br) return;
        ID2D1Layer* layer = nullptr;
        if (it.clipToSky && m_sky) {
            rt->CreateLayer(&layer);
            if (layer) rt->PushLayer(D2D1::LayerParameters(D2D1::InfiniteRect(), m_sky), layer);
        }
        rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(it.x, it.y), it.r, it.r), br);
        if (layer) { rt->PopLayer(); layer->Release(); }
        br->Release();
    }

    void DrawLabelText(ID2D1RenderTarget* rt, const raduk::sky::scene::Item& it) {
        IDWriteTextFormat* f = m_fmt[(int)it.font];
        if (!f || it.text.empty()) return;
        wchar_t w[200];
        if (MultiByteToWideChar(CP_UTF8, 0, it.text.c_str(), -1, w, 200) <= 0) return;
        const float h = m_fontPx * raduk::sky::scene::FontScale(it.font) * 1.6f;
        D2D1_RECT_F r;
        if (it.align == 1)      { r = D2D1::RectF(it.x - 1000, it.y, it.x + 1000, it.y + h); f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER); }
        else if (it.align == 2) { r = D2D1::RectF(it.x - 2000, it.y, it.x, it.y + h);        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING); }
        else                    { r = D2D1::RectF(it.x, it.y, it.x + 2000, it.y + h);        f->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING); }
        SetColour(it.c);
        rt->DrawText(w, (UINT32)wcslen(w), f, r, m_brush, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    void DrawGlyph(ID2D1RenderTarget* rt, const raduk::sky::scene::Item& it, const D2D1::Matrix3x2F& base) {
        using namespace raduk::sky;
        const auto& parts = glyph::Parts(it.kind);
        const int k = (int)it.kind;
        if (k < 0 || k >= kKinds || it.scale <= 0.0f) return;
        rt->SetTransform(D2D1::Matrix3x2F::Scale(it.scale, it.scale * it.stretch) *
                         D2D1::Matrix3x2F::Rotation(it.heading * 57.2957795f) *
                         D2D1::Matrix3x2F::Translation(it.x, it.y) * base);
        const float w = it.w / it.scale;   // the stroke is scaled with the glyph
        for (int i = 0; i < (int)parts.size() && i < kParts; ++i) {
            const auto& p = parts[i];
            const scene::Rgba& c = p.role == glyph::Role::Body ? it.body : p.role == glyph::Role::Panel ? it.panel
                                 : p.role == glyph::Role::Dark ? it.dark : p.role == glyph::Role::Accent ? it.accent : it.flame;
            if (c.a <= 0.0f) continue;
            ID2D1PathGeometry* g = Geometry(k, i, p);
            if (!g) continue;
            SetColour(c);
            rt->FillGeometry(g, m_brush);
            if (it.outline.a > 0.0f) { SetColour(it.outline); rt->DrawGeometry(g, m_brush, w); }
        }
        rt->SetTransform(base);
    }

    ID2D1PathGeometry* Geometry(int k, int i, const raduk::sky::glyph::Part& p) {
        ID2D1PathGeometry*& g = m_geo[k][i];
        if (g || p.pts.size() < 3) return g;
        if (FAILED(m_factory->CreatePathGeometry(&g)) || !g) return nullptr;
        ID2D1GeometrySink* s = nullptr;
        if (FAILED(g->Open(&s)) || !s) { g->Release(); g = nullptr; return nullptr; }
        s->BeginFigure(D2D1::Point2F(p.pts[0].x, p.pts[0].y), D2D1_FIGURE_BEGIN_FILLED);
        for (size_t j = 1; j < p.pts.size(); ++j) s->AddLine(D2D1::Point2F(p.pts[j].x, p.pts[j].y));
        s->EndFigure(D2D1_FIGURE_END_CLOSED);
        s->Close();
        s->Release();
        return g;
    }

    void ReleaseFonts() {
        for (auto*& f : m_fmt) if (f) { f->Release(); f = nullptr; }
        m_fontPx = 0.0f;
    }

    void MakeFonts(IDWriteFactory* dw, float px) {
        using raduk::sky::scene::Font;
        using raduk::sky::scene::FontScale;
        ReleaseFonts();
        m_fontPx = px;
        struct S { Font f; const wchar_t* face; DWRITE_FONT_WEIGHT wt; };
        const S s[] = {
            { Font::Label,     L"Barlow Condensed", DWRITE_FONT_WEIGHT_NORMAL },
            { Font::LabelBold, L"Barlow Condensed", DWRITE_FONT_WEIGHT_BOLD },
            { Font::Small,     L"Barlow Condensed", DWRITE_FONT_WEIGHT_NORMAL },
            { Font::Data,      L"Space Mono",       DWRITE_FONT_WEIGHT_NORMAL },
            { Font::Hero,      L"Space Mono",       DWRITE_FONT_WEIGHT_BOLD },
        };
        for (const auto& e : s)
            dw->CreateTextFormat(Fonts::FamilyFor(e.face), Fonts::CollectionFor(e.face), e.wt,
                                 DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                                 px * FontScale(e.f), L"en-us", &m_fmt[(int)e.f]);
    }

    ID2D1RenderTarget*   m_rt = nullptr;      // not owned: the window's
    ID2D1Factory*        m_factory = nullptr;
    ID2D1SolidColorBrush* m_brush = nullptr;
    ID2D1StrokeStyle*    m_dash = nullptr;
    ID2D1EllipseGeometry* m_sky = nullptr;
    float m_skyCx = 0, m_skyCy = 0, m_skyR = 0;
    ID2D1PathGeometry*   m_geo[kKinds][kParts] = {};
    IDWriteTextFormat*   m_fmt[5] = {};
    float                m_fontPx = 0.0f;
};

} // namespace raduk::gui
