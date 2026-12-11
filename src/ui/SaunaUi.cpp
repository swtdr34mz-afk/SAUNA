/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
#include "SaunaUi.h"
#include "BinaryData.h"
#include <cmath>
#include <map>

namespace sui
{
namespace
{
constexpr float PI = 3.14159265f;
struct Store {
    juce::Typeface::Ptr t[3];
    std::map<juce::uint64, juce::Image> knobs;
    Store()
    {
        t[0] = juce::Typeface::createSystemTypefaceFor(BinaryData::MichromaRegular_ttf, BinaryData::MichromaRegular_ttfSize);
        t[1] = juce::Typeface::createSystemTypefaceFor(BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
        t[2] = juce::Typeface::createSystemTypefaceFor(BinaryData::AnonymousProBold_ttf, BinaryData::AnonymousProBold_ttfSize);
    }
};
Store *store = nullptr;
Store &get()
{
    if (store == nullptr)
        store = new Store();
    return *store;
}
inline juce::uint32 hash2(int x, int y, juce::uint32 s)
{
    juce::uint32 h = (juce::uint32)x * 374761393u + (juce::uint32)y * 668265263u + s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}
inline float hf(juce::uint32 h) { return (float)(h & 0xffffff) / 16777216.0f; }
float vnoise(float x, float y, juce::uint32 s)
{
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - (float)xi, fy = y - (float)yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    float a = hf(hash2(xi, yi, s)), b = hf(hash2(xi + 1, yi, s)), c = hf(hash2(xi, yi + 1, s)), d = hf(hash2(xi + 1, yi + 1, s));
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy;
}
struct Rng {
    juce::uint32 s;
    explicit Rng(juce::uint32 seed) : s(seed * 2654435761u + 0x9E3779B9u) { if (!s) s = 1; next(); }
    float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float)(s >> 8) / 16777216.0f; }
    float bi() { return next() * 2.0f - 1.0f; }
};
struct V3 { float x, y, z; };
inline V3 norm3(V3 a) { float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); return {a.x / l, a.y / l, a.z / l}; }
inline float dot3(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
/* the lamp: to the left of the synth, above it; the eye in front of the middle (panel units, the panel 1600 x 990) */
const V3 LAMP{-250.0f, 160.0f, 900.0f}, EYE{800.0f, 520.0f, 2600.0f};
} // namespace

Resources::~Resources()
{
    delete store;
    store = nullptr;
    juce::Typeface::clearTypefaceCache();
}

juce::Font font(Face f, float h) { return juce::Font(juce::FontOptions(get().t[(int)f]).withHeight(h)); }
float textWidth(const juce::Font &f, const juce::String &t)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText(f, t, 0.0f, 0.0f);
    return ga.getBoundingBox(0, -1, true).getWidth();
}

void print(juce::Graphics &g, const juce::String &t, juce::Rectangle<float> r, float size, juce::Justification j, juce::Colour c, float tracking)
{
    auto f = font(Face::wide, size).withExtraKerningFactor(tracking);
    float w = textWidth(f, t);
    if (w > r.getWidth() && w > 0.0f)   /* too long for its place: a little narrower, never cut */
        f = f.withHorizontalScale(juce::jmax(0.78f, r.getWidth() / w));
    g.setColour(c);
    g.setFont(f);
    g.drawText(t, r, j, false);
}

/* ------------------------------------------------------------------------------------- the knob --- */
juce::Image knobFrame(float d, juce::Point<float> at, float turn, juce::uint32 seed, float scale)
{
    /* cached by size, place, turn (in 5 degree steps of the lobes' 51.4 degree period), seed */
    const int steps = 10;
    const float period = 2.0f * PI / 7.0f;
    float lobeTurn = std::fmod(turn, period);
    if (lobeTurn < 0)
        lobeTurn += period;
    const int step = (int)std::lround(lobeTurn / period * steps) % steps;
    const juce::uint64 key = ((juce::uint64)(int)(scale * 8) << 52) ^ ((juce::uint64)(int)(d * 4) << 40) ^
                             ((juce::uint64)(int)at.x << 26) ^ ((juce::uint64)(int)at.y << 12) ^ ((juce::uint64)step << 4) ^ (seed & 15u);
    auto &cache = get().knobs;
    if (auto it = cache.find(key); it != cache.end())
        return it->second;

    Rng rv(seed);
    const float tint = rv.bi() * 0.006f, polish = 0.75f + 0.25f * rv.next(), scuff = rv.next();
    const float size = d * 1.25f, R = d * 0.5f, C = size * 0.5f;
    const int S = juce::jmax(8, (int)std::ceil(size * scale));
    juce::Image img(juce::Image::ARGB, S, S, true);
    V3 lw{LAMP.x - at.x, LAMP.y - at.y, LAMP.z};
    const float dist = std::sqrt(dot3(lw, lw));
    const V3 l = {lw.x / dist, lw.y / dist, lw.z / dist}, eye = norm3({EYE.x - at.x, EYE.y - at.y, EYE.z});
    const V3 hv = norm3({l.x + eye.x, l.y + eye.y, l.z + eye.z});
    const float rot = (float)step / steps * period;
    /* the shape: a round collar, then seven lobes rising with scalloped flanks to a domed top */
    auto lobeR = [&](float th) {
        float c7 = 0.5f + 0.5f * std::cos(7.0f * (th - rot));
        return R * (0.885f + 0.115f * std::pow(c7, 0.45f));
    };
    auto height = [&](float x, float y) {
        float r = std::sqrt(x * x + y * y), th = std::atan2(y, x), Rl = lobeR(th), rho = r / Rl;
        if (r > R * 1.02f)
            return -1.0f;
        if (rho > 1.0f)   /* the collar between the lobes */
            return 2.0f * (1.0f - juce::jlimit(0.0f, 1.0f, (r / R - 0.9f) / 0.12f));
        if (rho < 0.74f)   /* the top: domed, a hair of noise in the moulding */
            return 11.0f + 1.6f * (1.0f - (rho / 0.74f) * (rho / 0.74f)) + 0.03f * vnoise(x * 1.5f, y * 1.5f, seed);
        float t = (rho - 0.74f) / 0.26f;   /* the flank: rounded over, then steep */
        return 11.0f - 9.0f * std::pow(t, 1.6f);
    };
    {
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(scale));
        /* its shadow on the panel, away from the lamp */
        const float sx = -l.x / l.z * 6.0f, sy = -l.y / l.z * 6.0f;
        for (int i = 0; i < 10; i++) {
            float t = (float)i / 9.0f, rr = R * 0.96f + t * 7.0f;
            g.setColour(juce::Colour::fromFloatRGBA(0, 0, 0, 0.09f * (1.0f - t)));
            g.fillEllipse(C - rr + sx * (0.4f + t), C - rr + sy * (0.4f + t), rr * 2, rr * 2);
        }
    }
    {
        juce::Image::BitmapData bd(img, juce::Image::BitmapData::readWrite);
        const int SS = 2;
        for (int yy = 0; yy < S; yy++)
            for (int xx = 0; xx < S; xx++) {
                float cr = 0, cg = 0, cb = 0, cov = 0;
                for (int sy = 0; sy < SS; sy++)
                    for (int sx = 0; sx < SS; sx++) {
                        float x = ((float)xx + ((float)sx + 0.5f) / SS) / scale - C, y = ((float)yy + ((float)sy + 0.5f) / SS) / scale - C;
                        float h0 = height(x, y);
                        if (h0 < 0.0f)
                            continue;
                        const float e = 0.05f;
                        V3 n = norm3({-(height(x + e, y) - h0) / e, -(height(x, y + e) - h0) / e, 1.0f});
                        float diff = std::max(0.0f, dot3(n, l)), nh = std::max(0.0f, dot3(n, hv));
                        float fres = std::pow(1.0f - std::max(0.0f, dot3(n, eye)), 4.0f);
                        /* glossy black: almost no colour of its own, the lamp's mirror image and the room's sheen */
                        float alb = 0.035f + tint;
                        bool top = h0 > 10.9f;
                        float ks = (top ? 0.55f : 0.85f) * polish, sh = top ? 160.0f : 60.0f;
                        if (top) {   /* fingers dull the top a little */
                            float sc = vnoise(x * 0.7f + 5, y * 0.7f, seed + 3) * scuff;
                            ks *= 1.0f - 0.45f * sc;
                            alb += 0.02f * sc;
                        }
                        float spec = ks * std::pow(nh, sh) + 0.05f * std::pow(nh, 6.0f) + 0.12f * fres;
                        float lv = alb * (0.3f + 0.9f * diff) * 255.0f;
                        cr += lv + spec * 255.0f;
                        cg += lv + spec * 252.0f;
                        cb += lv * 1.05f + spec * 246.0f;
                        cov += 1.0f;
                    }
                if (cov <= 0)
                    continue;
                float a = cov / (float)(SS * SS);
                auto k = juce::Colour((juce::uint8)juce::jlimit(0, 255, (int)(cr / cov)), (juce::uint8)juce::jlimit(0, 255, (int)(cg / cov)),
                                      (juce::uint8)juce::jlimit(0, 255, (int)(cb / cov)));
                auto under = bd.getPixelColour(xx, yy);
                bd.setPixelColour(xx, yy, under.interpolatedWith(k, a).withAlpha(juce::jmax(under.getFloatAlpha(), a)));
            }
    }
    {   /* dust in the scallops, a scratch on the top - turning with the knob */
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(scale));
        Rng rd(seed + 77);
        for (int i = 0, n = 4 + (int)(rd.next() * 7); i < n; i++) {
            float a = rd.next() * 2 * PI + rot, rr = R * (0.84f + 0.12f * rd.next()), sz = 0.18f + rd.next() * 0.3f;
            g.setColour(juce::Colour(0xffcfcac0).withAlpha(0.25f + 0.35f * rd.next()));
            g.fillEllipse(C + std::cos(a) * rr - sz, C + std::sin(a) * rr - sz, 2 * sz, 2 * sz);
        }
        if (rd.next() < 0.5f) {
            float a = rd.next() * 2 * PI + rot, rr = R * 0.4f * rd.next();
            float x0 = C + std::cos(a) * rr, y0 = C + std::sin(a) * rr, b = rd.next() * PI;
            g.setColour(juce::Colour(0x30ffffff));
            g.drawLine(x0, y0, x0 + std::cos(b) * R * 0.25f, y0 + std::sin(b) * R * 0.25f, 0.35f);
        }
    }
    if (cache.size() > 1500)
        cache.clear();
    cache[key] = img;
    return img;
}

void dial(juce::Graphics &g, juce::Point<float> c, float d, bool numbers)
{
    /* the ring: seven short arcs between the numbers, as printed on the original */
    const float r = d * 0.62f;
    g.setColour(col::print.withAlpha(0.92f));
    for (int i = 0; i < 6; i++) {
        float a0 = -0.75f * PI + 1.5f * PI * ((float)i + 0.22f) / 6.0f, a1 = -0.75f * PI + 1.5f * PI * ((float)i + 0.78f) / 6.0f;
        juce::Path p;
        p.addCentredArc(c.x, c.y, r, r, 0.0f, a0, a1, true);
        g.strokePath(p, juce::PathStrokeType(1.1f));
    }
    if (!numbers)
        return;
    auto f = font(Face::wide, d * 0.12f);
    g.setFont(f);
    for (int i = 0; i <= 6; i++) {
        float a = -0.75f * PI + 1.5f * PI * (float)i / 6.0f, rr = r + d * 0.11f;
        g.drawText(juce::String(i), juce::Rectangle<float>(c.x + std::sin(a) * rr - 8, c.y - std::cos(a) * rr - 6, 16, 12),
                   juce::Justification::centred, false);
    }
}

void ledDot(juce::Graphics &g, juce::Point<float> c, float r, float lit, juce::Colour on)
{
    lit = juce::jlimit(0.0f, 1.0f, lit);
    g.setColour(juce::Colour(0xff0a0a0a));
    g.fillEllipse(c.x - r - 1.2f, c.y - r - 1.2f, 2 * r + 2.4f, 2 * r + 2.4f);
    auto off = on.withMultipliedBrightness(0.22f).withMultipliedSaturation(0.8f);
    if (lit > 0.02f) {   /* the glow, inside its own little box */
        juce::ColourGradient glow(on.withAlpha(0.45f * lit), c.x, c.y, on.withAlpha(0.0f), c.x + r * 3.2f, c.y, true);
        g.setGradientFill(glow);
        g.fillEllipse(c.x - r * 3.2f, c.y - r * 3.2f, r * 6.4f, r * 6.4f);
    }
    juce::ColourGradient body(off.interpolatedWith(juce::Colours::white, 0.9f * lit).interpolatedWith(on, lit * 0.3f), c.x - r * 0.25f, c.y - r * 0.3f,
                              off.interpolatedWith(on, lit), c.x + r, c.y + r, true);
    g.setGradientFill(body);
    g.fillEllipse(c.x - r, c.y - r, 2 * r, 2 * r);
    g.setColour(juce::Colour(0x70ffffff));
    g.fillEllipse(c.x - r * 0.5f, c.y - r * 0.65f, r * 0.55f, r * 0.4f);
}

void key(juce::Graphics &g, juce::Rectangle<float> r, float lit, bool down, juce::uint32 seed, juce::Colour led)
{
    Rng rv(seed);
    auto b = r.reduced(r.getWidth() * 0.08f);
    /* the hole: dark, a soft shadow */
    g.setColour(juce::Colour(0xff0b0c0d));
    g.fillRoundedRectangle(b.expanded(2.0f), 2.5f);
    auto cap = b.reduced(1.5f).translated(rv.bi() * 0.4f, (down ? 1.0f : 0.0f) + rv.bi() * 0.3f);
    /* the cap: black, a satin top, a lit upper edge (the lamp is left and above) */
    juce::ColourGradient top(juce::Colour(0xff2a2b2d), cap.getX(), cap.getY(), juce::Colour(0xff121314), cap.getRight(), cap.getBottom(), false);
    g.setGradientFill(top);
    g.fillRoundedRectangle(cap, 2.0f);
    g.setColour(juce::Colour(0x38ffffff));
    g.drawLine(cap.getX() + 2, cap.getY() + 0.6f, cap.getRight() - 2, cap.getY() + 0.6f, 0.8f);
    g.setColour(juce::Colour(0x26ffffff));
    g.drawLine(cap.getX() + 0.6f, cap.getY() + 2, cap.getX() + 0.6f, cap.getBottom() - 2, 0.7f);
    /* the step between its two halves, as on the original keys */
    float mid = cap.getY() + cap.getHeight() * 0.42f;
    g.setColour(juce::Colour(0x66000000));
    g.drawLine(cap.getX() + 1, mid, cap.getRight() - 1, mid, 1.0f);
    g.setColour(juce::Colour(0x16ffffff));
    g.drawLine(cap.getX() + 1, mid + 1.0f, cap.getRight() - 1, mid + 1.0f, 0.7f);
    /* wear: the middle of the lower half rubbed smooth, a grain of dust */
    g.setColour(juce::Colour(0x0cffffff).withAlpha(0.03f + 0.05f * rv.next()));
    g.fillEllipse(cap.getCentreX() - cap.getWidth() * 0.25f, mid + cap.getHeight() * 0.15f, cap.getWidth() * 0.5f, cap.getHeight() * 0.3f);
    ledDot(g, {cap.getCentreX(), cap.getY() + cap.getHeight() * 0.21f}, juce::jmax(2.0f, cap.getWidth() * 0.1f), lit, led);
}

void oledGlass(juce::Graphics &g, juce::Rectangle<float> r)
{
    /* smoked glass: a soft, edgeless streak of the lamp from the left, brighter at the top, the bezel's shadow below */
    juce::ColourGradient streak(juce::Colour(0x10ffffff), r.getX(), r.getY(), juce::Colour(0x00ffffff), r.getX() + r.getWidth() * 0.55f, r.getBottom(), false);
    g.setGradientFill(streak);
    g.fillRect(r);
    juce::ColourGradient top(juce::Colour(0x0affffff), r.getX(), r.getY(), juce::Colour(0x00ffffff), r.getX(), r.getY() + r.getHeight() * 0.35f, false);
    g.setGradientFill(top);
    g.fillRect(r);
    juce::ColourGradient shade(juce::Colour(0x00000000), r.getX(), r.getBottom() - r.getHeight() * 0.2f, juce::Colour(0x50000000), r.getX(), r.getBottom(), false);
    g.setGradientFill(shade);
    g.fillRect(r);
}
} // namespace sui
