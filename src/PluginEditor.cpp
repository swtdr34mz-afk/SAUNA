/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
#include "PluginEditor.h"
#include "SwtdGesture.h"
#include "SwtdMidiLearn.h"
#include "SwtdPresets.h"
#include "WindowMath.h"
#include "WindowSize.h"
#include "ui/Art.h"
#include "BinaryData.h"
#include "../common/SwtdPicture.h"

using namespace sna;
using Panel = SaunaPanel;

namespace
{
constexpr float PI = 3.14159265f;
constexpr double SHOW_FOR = 1.6;
constexpr float PX = 1600.0f / 2440.0f;   /* the layout is measured on a photo 2440 wide: its pixels to panel units */
inline juce::Point<float> at(float x, float y) { return {x * PX, y * PX}; }
inline juce::Rectangle<float> box(float x0, float y0, float x1, float y1) { return {x0 * PX, y0 * PX, (x1 - x0) * PX, (y1 - y0) * PX}; }
constexpr float KD = 112.0f * PX, KD_BIG = 150.0f * PX, KD_SMALL = 70.0f * PX;   /* the knobs' diameters */
constexpr float KEY = 62.0f * PX;                                               /* a key's size */

/* the sections (photo pixels): their area and title */
struct Sec { const char *title; float x0, y0, x1, y1; };
const Sec MAIN_SEC[] = {{"ENVELOPE", 180, 170, 1475, 395}, {"GENERATOR", 180, 408, 1475, 630}, {"FEEDBACK", 190, 643, 757, 863},
                        {"SATURATION", 773, 643, 1220, 863}, {"PATCH", 1237, 643, 1472, 863}, {"DELAY BOX", 193, 878, 1222, 1097},
                        {"", 1237, 878, 1472, 1097}, {"FILTER", 196, 1108, 580, 1325}, {"VOICE", 595, 1108, 1222, 1325},
                        {"LFO", 1235, 1108, 2235, 1325}, {"REVERBERATOR", 1487, 643, 2245, 1097}, {"", 1490, 170, 2250, 630}};
const Sec STUDIO_SEC[] = {{"EXCITER", 180, 170, 1475, 395}, {"PIPE", 180, 408, 1475, 630}, {"EXPRESSION", 190, 643, 1222, 1097},
                          {"PLAYING", 196, 1108, 1222, 1325}, {"PATCH", 1237, 643, 1472, 863}, {"", 1237, 878, 1472, 1097},
                          {"LFO", 1235, 1108, 2235, 1325}, {"REVERBERATOR", 1487, 643, 2245, 1097}, {"", 1490, 170, 2250, 630}};

bool hostMenu(juce::Component &c, const juce::MouseEvent &e, juce::RangedAudioParameter *p)
{
    if (!e.mods.isPopupMenu())
        return false;
    if (p)
        swtd::MidiLearn::showMenuFor(c, p);   /* MIDI Learn / Forget MIDI, then the host's menu */
    return true;
}
float pixelScale(juce::Graphics &g)
{
    float s = g.getInternalContext().getPhysicalPixelScaleFactor();
    return juce::jlimit(0.25f, 4.0f, std::round(s * 4.0f) / 4.0f);
}

/* ---------------------------------------------------------------------------------- the knob --- */
/* a knob: the whole cap turns (its lobes and its line), the white line printed on the top */
class Knob : public juce::Component, public Panel::Live, public juce::SettableTooltipClient
{
public:
    Knob(Panel &p, int prm, float diameter, juce::String nm) : panel(p), index(prm), prmp(p.param(prm)), d(diameter), name(std::move(nm))
    {
        setRepaintsOnMouseActivity(false);
    }
    void bind(int prm)   /* (the LFO knobs follow LFO SELECT) */
    {
        index = prm;
        prmp = panel.param(prm);
        shown = -1.0f;
        poll();
    }
    void paint(juce::Graphics &g) override
    {
        const float a = -0.75f * PI + 1.5f * PI * juce::jlimit(0.0f, 1.0f, shown);
        sui::paintKnob(g, getLocalBounds().toFloat().getCentre(), d * 0.9f, a, (juce::uint32)(getX() * 131 + getY() * 7919));
    }
    void poll() override
    {
        float v = prmp ? prmp->getValue() : 0.0f;
        if (v != shown) {
            shown = v;
            repaint();
        }
    }
    bool hitTest(int x, int y) override { return getLocalBounds().toFloat().getCentre().getDistanceFrom({(float)x, (float)y}) < d * 0.55f; }
    void mouseDown(const juce::MouseEvent &e) override
    {
        right = hostMenu(*this, e, prmp);
        if (right || !prmp)
            return;
        startY = e.position.y;
        startV = prmp->getValue();
        swtd::gestureBegin(prmp);
        panel.touch(index);
    }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        if (right || !prmp)
            return;
        prmp->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, startV + (startY - e.position.y) / (e.mods.isShiftDown() ? 900.0f : 220.0f)));
        panel.touch(index);
    }
    void mouseUp(const juce::MouseEvent &) override
    {
        if (right) {
            right = false;
            return;
        }
        if (prmp)
            swtd::gestureEnd(prmp);
    }
    void mouseDoubleClick(const juce::MouseEvent &) override
    {
        if (prmp) {
            swtd::gestureBegin(prmp);
            prmp->setValueNotifyingHost(prmp->getDefaultValue());
            swtd::gestureEnd(prmp);
            panel.touch(index);
        }
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override
    {
        if (!prmp)
            return;
        prmp->setValueNotifyingHost(juce::jlimit(0.0f, 1.0f, prmp->getValue() + w.deltaY * 0.05f));
        swtd::gestureTouch(this, prmp);
        panel.touch(index);
    }
    swtd::Found tip() const
    {
        /* (labels printed twice on the panel: the manual's line of the right section) */
        if (index == sna::P_DECAY) return {prmp, "PIPE DECAY"};
        if (index == sna::P_RELEASE) return {prmp, "PIPE RELEASE"};
        if (index == sna::N_KEY) return {prmp, "GENERATOR KEYTRACK"};
        return {prmp, name};
    }

private:
    Panel &panel;
    int index;
    juce::RangedAudioParameter *prmp;
    float d, shown = -1.0f, startY = 0.0f, startV = 0.0f;
    bool right = false;
    juce::String name;
};

/* ----------------------------------------------------------------------------------- a key --- */
/* a square key with its red LED: a switch (on/off), a choice it steps through, or something to do */
class Key : public juce::Component, public Panel::Live
{
public:
    std::function<float()> lit;          /* the LED */
    std::function<void(bool)> press;     /* down / up */
    juce::RangedAudioParameter *prmp = nullptr;
    juce::String name;
    Key(juce::String nm) : name(std::move(nm)) {}
    void paint(juce::Graphics &g) override
    {
        sui::key(g, getLocalBounds().toFloat(), shownLit, down, (juce::uint32)(getX() * 31 + getY()));
    }
    void poll() override
    {
        float l = lit ? lit() : 0.0f;
        if (std::abs(l - shownLit) > 0.01f) {
            shownLit = l;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (hostMenu(*this, e, prmp))
            return;
        down = true;
        repaint();
        if (press)
            press(true);
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (e.mods.isPopupMenu() || !down)
            return;
        down = false;
        repaint();
        if (press)
            press(false);
    }
    swtd::Found tip() const { return {prmp, name == "TUNE" ? juce::String("AUTO TUNE") : name == "REVERB" ? juce::String("REVERB ON") : name == "OG" ? juce::String("OG MODE") : name}; }

private:
    bool down = false;
    float shownLit = -1.0f;
};

/* a two-LED key (MODE: MONO, UNISON, POLY as the panel's dots say) */
class ModeKey : public juce::Component, public Panel::Live
{
public:
    explicit ModeKey(juce::RangedAudioParameter *p) : prmp(p) {}
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat();
        sui::key(g, r, 0.0f, false, 77u);
        /* the two LEDs: MONO ●○, UNISON ○●, POLY ●● */
        const bool a = mode != 2 /* not unison: left on */, b = mode != 1;
        auto cap = r.reduced(r.getWidth() * 0.08f + 1.5f);
        float y = cap.getY() + cap.getHeight() * 0.21f, rr = juce::jmax(2.0f, cap.getWidth() * 0.1f);
        sui::ledDot(g, {cap.getX() + cap.getWidth() * 0.32f, y}, rr, a ? 1.0f : 0.0f, sui::col::red);
        sui::ledDot(g, {cap.getX() + cap.getWidth() * 0.68f, y}, rr, b ? 1.0f : 0.0f, sui::col::red);
    }
    void poll() override
    {
        int m = prmp ? (int)std::lround(prmp->convertFrom0to1(prmp->getValue())) : 0;
        if (m != mode) {
            mode = m;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override
    {
        if (hostMenu(*this, e, prmp) || !prmp)
            return;
        static const int next[3] = {1, 2, 0};   /* POLY -> MONO -> UNISON -> POLY */
        swtd::gestureBegin(prmp);
        prmp->setValueNotifyingHost(prmp->convertTo0to1((float)next[juce::jlimit(0, 2, mode)]));
        swtd::gestureEnd(prmp);
    }
    swtd::Found tip() const { return {prmp, "MODE"}; }

private:
    juce::RangedAudioParameter *prmp;
    int mode = -1;
};

/* LFO SELECT: a knob on five stops, an LED at each */
class LfoSelect : public juce::Component, public Panel::Live
{
public:
    explicit LfoSelect(Panel &p) : panel(p) {}
    void paint(juce::Graphics &g) override
    {
        auto c = getLocalBounds().toFloat().getCentre();
        const float d = KD * 0.9f;
        const float a = -0.6f * PI + 1.2f * PI * (float)sel / 4.0f;
        for (int i = 0; i < 5; i++) {
            float b = -0.6f * PI + 1.2f * PI * (float)i / 4.0f, r = d * 0.78f;
            sui::ledDot(g, {c.x + std::sin(b) * r, c.y - std::cos(b) * r}, 2.6f, i == sel ? 1.0f : 0.0f, sui::col::red);
        }
        sui::paintKnob(g, c, d, a, 4242u);
    }
    void poll() override
    {
        if (panel.lfoSel != sel) {
            sel = panel.lfoSel;
            repaint();
        }
    }
    void mouseDown(const juce::MouseEvent &e) override { y0 = e.position.y; s0 = panel.lfoSel; }
    void mouseDrag(const juce::MouseEvent &e) override { choose(s0 + (int)((y0 - e.position.y) / 18.0f)); }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (e.mouseWasClicked() && !e.mods.isPopupMenu())
            choose((panel.lfoSel + 1) % 5);
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override { choose(panel.lfoSel + (swtd::wheelSteps(this, w))); }
    void choose(int s)
    {
        s = juce::jlimit(0, 4, s);
        panel.lfoSel = s;
        panel.showLfo();
    }
    swtd::Found tip() const { return {nullptr, "LFO SELECT"}; }

private:
    Panel &panel;
    int sel = -1, s0 = 0;
    float y0 = 0.0f;
};

/* the encoders beside the display: PROGRAM (and a click: the list), EXCITER */
class Encoder : public juce::Component
{
public:
    Encoder(juce::String nm, std::function<void(int)> st, std::function<void()> cl) : name(std::move(nm)), step(std::move(st)), click(std::move(cl)) {}
    void paint(juce::Graphics &g) override
    {
        auto c = getLocalBounds().toFloat().getCentre();
        const float d = KD * 0.95f;
        /* the dashed ring printed around it */
        g.setColour(sui::col::print.withAlpha(0.85f));
        for (int i = 0; i < 24; i++) {
            float a0 = 2 * PI * (float)i / 24.0f, a1 = a0 + 2 * PI / 48.0f;
            juce::Path p;
            p.addCentredArc(c.x, c.y, d * 0.64f, d * 0.64f, 0.0f, a0, a1, true);
            g.strokePath(p, juce::PathStrokeType(1.2f));
        }
        sui::paintKnob(g, c, d, turn, (juce::uint32)(getX() + 9), false);   /* (an encoder: no line, as on the original) */
    }
    void mouseDown(const juce::MouseEvent &e) override { y0 = e.position.y; acc = 0; }
    void mouseDrag(const juce::MouseEvent &e) override
    {
        float dy = y0 - e.position.y;
        int n = (int)(dy / 22.0f);
        if (n != acc) {
            go(n - acc);
            acc = n;
        }
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (e.mouseWasClicked() && !e.mods.isPopupMenu() && click)
            click();
    }
    void mouseWheelMove(const juce::MouseEvent &, const juce::MouseWheelDetails &w) override { go(swtd::wheelSteps(this, w)); }
    void go(int d)
    {
        turn += 0.45f * (float)d;
        repaint();
        if (step)
            step(d);
    }
    swtd::Found tip() const { return {nullptr, name}; }

private:
    juce::String name;
    std::function<void(int)> step;
    std::function<void()> click;
    float y0 = 0.0f, turn = 0.3f;
    int acc = 0;
};

/* the OLED: the program, the exciter and the voices; a touched control's value; LFO n -> its destination */
class Oled : public juce::Component, public Panel::Live
{
public:
    explicit Oled(Panel &p) : panel(p) {}
    void paint(juce::Graphics &g) override
    {
        auto r = getLocalBounds().toFloat();
        g.setColour(sui::col::oledBg);
        g.fillRect(r);
        auto in = r.reduced(r.getWidth() * 0.04f, r.getHeight() * 0.1f);
        g.setColour(sui::col::oled);
        /* the frame at the top, as the original's screen has it */
        g.drawRoundedRectangle(in.getX(), in.getY(), in.getWidth(), in.getHeight() * 0.12f, in.getHeight() * 0.06f, 1.0f);
        auto body = in.withTrimmedTop(in.getHeight() * 0.2f);
        auto mono = [&](float h) { return sui::font(sui::Face::mono, h); };
        if (lines[0].isNotEmpty()) {
            g.setFont(mono(body.getHeight() * 0.28f));
            g.drawText(lines[0], body.removeFromTop(body.getHeight() * 0.3f), juce::Justification::centred, false);
            g.setFont(mono(body.getHeight() * 0.58f));
            g.drawText(lines[1], body.removeFromTop(body.getHeight() * 0.62f), juce::Justification::centred, false);
            g.setColour(sui::col::oled.withAlpha(0.75f));
            g.setFont(mono(body.getHeight() * 0.7f));
            g.drawText(lines[2], body, juce::Justification::centred, false);
        }
        sui::oledGlass(g, r);
    }
    void poll() override
    {
        juce::String l[3];
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        auto &proc = panel.proc;
        const int ex = (int)std::lround(proc.apvts.getRawParameterValue("p_exciter")->load());
        static const char *EX[4] = {"STEAM", "REED", "JET", "LIPS"};
        if (now - panel.shownAt < SHOW_FOR && panel.lfoShown) {
            const int st = L2_DEST - L1_DEST, k = panel.lfoSel;
            int dest = (int)std::lround(proc.apvts.getRawParameterValue(PARAMS[L1_DEST + k * st].id)->load());
            l[0] = "LFO " + juce::String(k + 1);
            l[1] = juce::String::fromUTF8("\xe2\x86\x92 ") + lfoDestName(dest);
            l[2] = "CLICK: DESTINATION";
        } else if (now - panel.shownAt < SHOW_FOR && panel.shownParam >= 0) {
            const int i = panel.shownParam;
            char t[32];
            paramText(i, proc.apvts.getRawParameterValue(PARAMS[i].id)->load(), t, sizeof t);
            {   /* a synced LFO's SPEED: the division it picks (as the engine), not a number */
                const int st = L2_DEST - L1_DEST, o = i - L1_SPEED;
                if (o >= 0 && o % st == 0 && o / st < 5 && proc.apvts.getRawParameterValue(PARAMS[L1_SYNC + o].id)->load() > 0.5f)
                    std::snprintf(t, sizeof t, "%s", syncName(syncIndex(proc.apvts.getRawParameterValue(PARAMS[i].id)->load())));
            }
            l[0] = juce::String(PARAMS[i].name).toUpperCase();
            l[1] = t;
            l[2] = EX[ex & 3];
        } else {
            l[0] = "PROGRAM " + juce::String(proc.getCurrentProgram() + 1);
            l[1] = proc.getProgramName(proc.getCurrentProgram());
            l[2] = juce::String(EX[ex & 3]) + "   " + juce::String(proc.voices.load()) + "/8";
        }
        if (l[0] != lines[0] || l[1] != lines[1] || l[2] != lines[2]) {
            for (int k = 0; k < 3; k++)
                lines[k] = l[k];
            repaint();
        }
    }
    void mouseUp(const juce::MouseEvent &e) override
    {
        if (!e.mouseWasClicked() || e.mods.isPopupMenu())
            return;
        const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
        if (panel.lfoShown && now - panel.shownAt < SHOW_FOR + 2.0) {
            juce::PopupMenu m;
            const int st = L2_DEST - L1_DEST, prm = L1_DEST + panel.lfoSel * st;
            auto *p = panel.param(prm);
            const int cur = (int)std::lround(p->convertFrom0to1(p->getValue()));
            for (int d = 0; d < NLFODEST; d++)
                m.addItem(d + 1, lfoDestName(d), true, d == cur);
            juce::Component::SafePointer<Oled> self(this);
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [self, p](int r) {
                if (r > 0 && self) {
                    swtd::gestureBegin(p);
                    p->setValueNotifyingHost(p->convertTo0to1((float)(r - 1)));
                    swtd::gestureEnd(p);
                    self->panel.showLfo();
                }
            });
            return;
        }
        panel.programMenu();
    }
    swtd::Found tip() const { return {nullptr, "DISPLAY"}; }

private:
    Panel &panel;
    juce::String lines[3];
};

/* the reverberator's meters: seven LEDs a side, red - yellow - green outward from the middle as on the original */
class Meter : public juce::Component, public Panel::Live
{
public:
    Meter(Panel &p, bool rightSide) : panel(p), right(rightSide) {}
    void paint(juce::Graphics &g) override
    {
        static const juce::uint32 COL[7] = {0xff38ff3c, 0xff38ff3c, 0xff38ff3c, 0xff1d7f5a, 0xffffc21a, 0xffffa21a, 0xffff2a1c};
        auto r = getLocalBounds().toFloat();
        const float db = level > 1e-6f ? 20.0f * std::log10(level) : -90.0f;
        for (int i = 0; i < 7; i++) {
            const int k = right ? i : 6 - i;   /* (green toward the middle) */
            const float thr = -36.0f + 6.0f * (float)k;
            float x = r.getX() + r.getWidth() * ((float)i + 0.5f) / 7.0f;
            sui::ledDot(g, {x, r.getCentreY()}, 3.0f, db > thr ? 1.0f : 0.0f, juce::Colour(COL[k]));   /* (its glow inside the meter's box) */
        }
    }
    void poll() override
    {
        float l = right ? panel.proc.meterR.load() : panel.proc.meterL.load();
        if (std::abs(l - level) > 0.003f) {
            level = l;
            repaint();
        }
    }

private:
    Panel &panel;
    bool right;
    float level = 0.0f;
};

/* where each control sits (photo pixels) and what it is */
struct KnobAt { int param; float x, y; const char *name; float d; };
const KnobAt MAIN_KNOBS[] = {
    {S_ATT, 288, 300, "ATTACK", KD}, {S_DEC, 465, 300, "DECAY", KD}, {S_SUS, 643, 300, "SUSTAIN", KD}, {S_REL, 822, 300, "RELEASE", KD},
    {S_KEYT, 1000, 300, "KEYTRACK", KD}, {S_VEL, 1178, 300, "VELOCITY", KD},
    {S_MIX, 288, 540, "DC/NOISE", KD}, {N_CUT, 465, 540, "CUTOFF", KD}, {N_RES, 643, 540, "RESONANCE", KD}, {N_KEY, 822, 540, "KEYTRACK", KD},
    {N_ENV, 1000, 540, "ENV.AMT.", KD}, {S_GAIN, 1178, 540, "GAIN", KD},
    {P_PUSH, 292, 775, "PUSH", KD}, {P_DECAY, 469, 775, "DECAY", KD}, {P_RELEASE, 645, 775, "RELEASE", KD},
    {P_SAT, 900, 775, "SOFT / HARD", KD}, {P_SYM, 1090, 775, "SYMMETRY", KD},
    {P_TUNE, 296, 1005, "TUNE", KD}, {P_FINE, 471, 1005, "FINE", KD}, {P_STIFF, 684, 1005, "HARMONICS", KD}, {P_SPLITPT, 861, 1005, "SPLITPOINT", KD},
    {P_HPF, 300, 1235, "HIGHPASS", KD}, {P_LPF, 474, 1235, "LOWPASS", KD},
    {V_DETUNE, 686, 1235, "DRIFT", KD}, {V_GLIDE, 862, 1235, "GLIDE T", KD},
};
const KnobAt COMMON_KNOBS[] = {
    {P_VOL, 1355, 775, "VOLUME", KD},
    {R_SPREAD, 1597, 790, "SPREAD", KD}, {R_MIX, 1865, 818, "MIX", KD_BIG}, {MASTER, 2130, 790, "MASTER VOLUME", KD},
    {R_LOW, 1597, 1010, "BASS", KD}, {R_HIGH, 1773, 1010, "TREBLE", KD}, {R_SIZE, 1950, 1010, "SIZE", KD}, {R_SPIN, 2127, 1010, "SPIN", KD},
};
const KnobAt STUDIO_KNOBS[] = {
    {P_EMB, 822, 300, "EMBOUCHURE", KD}, {P_BELL, 1000, 300, "BELL", KD}, {P_BRASS, 1178, 300, "BRASSINESS", KD}, {S_CHIFF, 1357, 300, "CHIFF", KD},
    {P_DIFF, 288, 540, "DIFFUSION", KD}, {P_APTUNE, 465, 540, "DIFF. TUNE", KD}, {P_DECKEY, 643, 540, "DECAY KEYTRK", KD},
    {P_HPCOMP, 822, 540, "HP COMP", KD}, {P_LPCOMP, 1000, 540, "LP COMP", KD}, {V_SPREAD, 1178, 540, "VOICE SPREAD", KD},
    {V_VIB, 300, 1235, "VIBRATO", KD}, {V_VIBRATE, 474, 1235, "VIB. RATE", KD}, {V_BEND, 686, 1235, "BEND", KD}, {V_MPEBEND, 862, 1235, "MPE BEND", KD},
};
/* the expression matrix: rows (sources) x columns (destinations) */
const char *const MX_ROW[4] = {"WHEEL", "PRESSURE", "BREATH", "SLIDE"};
const char *const MX_COL[6] = {"STEAM", "PITCH", "LOWPASS", "HIGHPASS", "REVERB", "EMBOUCH."};
float mxX(int c) { return 420.0f + 150.0f * (float)c; }
float mxY(int r) { return 742.0f + 92.0f * (float)r; }
/* the LFO's four knobs follow LFO SELECT */
const float LFO_KX[4] = {1595, 1770, 1945, 2120};
const char *const LFO_KN[4] = {"DELAY", "SPEED", "SHAPE", "AMOUNT"};
} // namespace

/* ======================================================================================= panel === */
Panel::SaunaPanel(SaunaProcessor &p) : proc(p)
{
    setOpaque(true);
    build();
    startTimerHz(30);
}

Panel::~SaunaPanel() { stopTimer(); }

juce::RangedAudioParameter *Panel::param(int i) const { return proc.apvts.getParameter(SaunaProcessor::paramId(i)); }

template <class T, class... A> T *Panel::add(std::vector<std::unique_ptr<juce::Component>> &into, A &&...a)
{
    auto c = std::make_unique<T>(std::forward<A>(a)...);
    T *raw = c.get();
    addAndMakeVisible(*raw);
    if (auto *l = dynamic_cast<Live *>(raw))
        live.push_back(l);
    into.push_back(std::move(c));
    return raw;
}

void Panel::build()
{
    auto placeKnob = [&](std::vector<std::unique_ptr<juce::Component>> &into, const KnobAt &k) {
        auto *c = add<Knob>(into, *this, k.param, k.d, juce::String(k.name));
        c->setBounds(juce::Rectangle<float>(k.d * 1.32f + 18.0f, k.d * 1.32f + 18.0f).withCentre(at(k.x, k.y)).toNearestInt());
        return c;
    };
    auto keyAt = [&](std::vector<std::unique_ptr<juce::Component>> &into, float x, float y, const char *nm) {
        auto *k = add<Key>(into, juce::String(nm));
        k->setBounds(juce::Rectangle<float>(KEY, KEY * 1.32f).withCentre(at(x, y)).toNearestInt());
        return k;
    };
    auto toggle = [&](Key *k, int prm) {   /* a switch: its parameter on/off, the LED shows it */
        auto *p = param(prm);
        k->prmp = p;
        k->lit = [p] { return p->getValue() > 0.5f ? 1.0f : 0.0f; };
        k->press = [this, p, prm](bool down) {
            if (!down)
                return;
            swtd::gestureBegin(p);
            p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
            swtd::gestureEnd(p);
            touch(prm);
        };
    };
    for (auto &k : MAIN_KNOBS)
        placeKnob(mainParts, k);
    for (auto &k : COMMON_KNOBS)
        placeKnob(commonParts, k);
    for (auto &k : STUDIO_KNOBS)
        placeKnob(studioParts, k);
    for (int r = 0; r < 4; r++)
        for (int c = 0; c < 6; c++) {
            const int prm = M_WHEEL_GEN + r * (M_PRESS_GEN - M_WHEEL_GEN) + c;
            placeKnob(studioParts, {prm, mxX(c), mxY(r), "", KD_SMALL});
        }
    /* the main page's keys */
    toggle(keyAt(mainParts, 1357, 320, "LEGATO"), S_LEGATO);
    toggle(keyAt(mainParts, 1316, 560, "MPE"), V_MPE);
    toggle(keyAt(mainParts, 1397, 560, "1-POLE"), N_1POLE);
    toggle(keyAt(mainParts, 1030, 1020, "SPLIT"), P_SPLIT);
    toggle(keyAt(mainParts, 1133, 1020, "POLARITY"), P_POL);
    toggle(keyAt(mainParts, 1030, 1250, "GLIDE"), V_PORTA);
    {
        auto *m = add<ModeKey>(mainParts, param(V_MODE));
        m->setBounds(juce::Rectangle<float>(KEY, KEY * 1.32f).withCentre(at(1133, 1250)).toNearestInt());
    }
    /* the studio page's: the exciters, symmetry mode */
    static const char *EXN[4] = {"STEAM", "REED", "JET", "LIPS"};
    for (int e = 0; e < 4; e++) {
        auto *k = keyAt(studioParts, 250.0f + 125.0f * (float)e, 320, EXN[e]);
        auto *p = param(P_EXCITER);
        k->prmp = p;
        k->lit = [p, e] { return (int)std::lround(p->convertFrom0to1(p->getValue())) == e ? 1.0f : 0.0f; };
        k->press = [this, p, e](bool down) {
            if (!down)
                return;
            swtd::gestureBegin(p);
            p->setValueNotifyingHost(p->convertTo0to1((float)e));
            swtd::gestureEnd(p);
            touch(P_EXCITER);
        };
    }
    toggle(keyAt(studioParts, 1357, 560, "SYM B"), P_SYMMODE);
    /* both pages: PLAY, TUNE, SYNC, STUDIO */
    {
        auto *k = keyAt(commonParts, 1280, 1020, "PLAY");
        k->lit = [this] { return proc.playHeld.load() ? 1.0f : 0.0f; };
        k->press = [this](bool down) {
            if (down)
                proc.playHeld = !proc.playHeld.load();
        };
    }
    toggle(keyAt(commonParts, 1356, 1020, "TUNE"), P_AUTOTUNE);
    /* OG: SAUNA's first voicing (off: knobs and pipe as the measured hardware) */
    toggle(keyAt(commonParts, 1580, 395, "OG"), P_OG);
    {   /* REVERB: lit while the reverb is on; out, it is not computed at all (MASTER VOLUME still works) */
        auto *k = keyAt(commonParts, 1432, 1020, "REVERB");
        auto *p = param(R_BYPASS);
        k->prmp = p;
        k->lit = [p] { return p->getValue() > 0.5f ? 0.0f : 1.0f; };
        k->press = [this, p](bool down) {
            if (!down)
                return;
            swtd::gestureBegin(p);
            p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
            swtd::gestureEnd(p);
            touch(R_BYPASS);
        };
    }
    {
        auto *k = keyAt(commonParts, 1447, 1250, "SYNC");
        k->lit = [this] {
            auto *p = param(L1_SYNC + lfoSel * (L2_DEST - L1_DEST));
            return p->getValue() > 0.5f ? 1.0f : 0.0f;
        };
        k->press = [this](bool down) {
            if (!down)
                return;
            auto *p = param(L1_SYNC + lfoSel * (L2_DEST - L1_DEST));
            swtd::gestureBegin(p);
            p->setValueNotifyingHost(p->getValue() > 0.5f ? 0.0f : 1.0f);
            swtd::gestureEnd(p);
            showLfo();
        };
    }
    {
        auto *k = keyAt(commonParts, 1868, 560, "STUDIO");
        k->lit = [this] { return studio ? 1.0f : 0.0f; };
        k->press = [this](bool down) {
            if (down)
                setStudio(!studio);
        };
    }
    /* LFO: the selector and its four knobs (they follow it) */
    add<LfoSelect>(commonParts, *this)->setBounds(juce::Rectangle<float>(KD * 1.7f, KD * 1.7f).withCentre(at(1322, 1240)).toNearestInt());
    for (int i = 0; i < 4; i++) {
        static const int base[4] = {L1_DELAY, L1_SPEED, L1_SHAPE, L1_AMT};
        placeKnob(commonParts, {base[i], LFO_KX[i], 1235, LFO_KN[i], KD});
    }
    /* the display, its encoders, the meters */
    add<Oled>(commonParts, *this)->setBounds(box(1675, 318, 2065, 420).toNearestInt());
    add<Encoder>(commonParts, juce::String("PROGRAM"), [this](int d) { stepProgram(d); }, [this] { programMenu(); })
        ->setBounds(juce::Rectangle<float>(KD * 1.45f + 18.0f, KD * 1.45f + 18.0f).withCentre(at(1737, 545)).toNearestInt());
    add<Encoder>(commonParts, juce::String("EXCITER"), [this](int d) { stepExciter(d); }, [this] { setStudio(!studio); })
        ->setBounds(juce::Rectangle<float>(KD * 1.45f + 18.0f, KD * 1.45f + 18.0f).withCentre(at(2000, 545)).toNearestInt());
    add<Meter>(commonParts, *this, false)->setBounds(box(1505, 655, 1705, 692).toNearestInt());
    add<Meter>(commonParts, *this, true)->setBounds(box(2022, 655, 2222, 692).toNearestInt());
    setStudio(false);
}

void Panel::setStudio(bool on)
{
    studio = on;
    for (auto &c : mainParts)
        c->setVisible(!on);
    for (auto &c : studioParts)
        c->setVisible(on);
    repaint();
}

void Panel::showLfo()
{
    /* the LFO knobs now set the selected LFO */
    const int st = L2_DEST - L1_DEST;
    static const int base[4] = {L1_DELAY, L1_SPEED, L1_SHAPE, L1_AMT};
    int i = 0;
    for (auto &c : commonParts)
        if (auto *k = dynamic_cast<Knob *>(c.get())) {
            auto t = k->tip().label;
            for (int j = 0; j < 4; j++)
                if (t == LFO_KN[j])
                    k->bind(base[j] + lfoSel * st), ++i;
        }
    lfoShown = true;
    shownAt = juce::Time::getMillisecondCounterHiRes() * 0.001;
}

void Panel::touch(int prm)
{
    const int st = L2_DEST - L1_DEST;
    if (prm >= L1_DEST && prm < L1_DEST + 5 * st) {
        showLfo();
        return;
    }
    lfoShown = false;
    shownParam = prm;
    shownAt = juce::Time::getMillisecondCounterHiRes() * 0.001;
}

void Panel::stepProgram(int d)
{
    const int n = proc.programCount();
    if (n > 0)
        proc.setCurrentProgram((juce::jlimit(0, n - 1, proc.getCurrentProgram()) + d + n) % n);
    shownParam = -1;
    shownAt = -10.0;
}

void Panel::stepExciter(int d)
{
    auto *p = param(P_EXCITER);
    int e = ((int)std::lround(p->convertFrom0to1(p->getValue())) + d + 4) % 4;
    swtd::gestureBegin(p);
    p->setValueNotifyingHost(p->convertTo0to1((float)e));
    swtd::gestureEnd(p);
    touch(P_EXCITER);
}

void Panel::programMenu()
{
    juce::PopupMenu m, user;
    const int cur = proc.getCurrentProgram();
    for (int i = 0; i < numPresets(); i++)
        m.addItem(1 + i, presetName(i), true, i == cur);
    std::map<juce::String, juce::PopupMenu> cats;
    for (size_t i = 0; i < proc.userPresets.size(); i++) {
        const int idx = numPresets() + (int)i;
        auto &c = proc.userCategories[i];
        if (c.isEmpty())
            user.addItem(1 + idx, proc.userPresets[i].name, true, idx == cur);
        else
            cats[c].addItem(1 + idx, proc.userPresets[i].name, true, idx == cur);
    }
    for (auto &[name, sub] : cats)
        user.addSubMenu(name, sub);
    if (proc.userPresets.size() > 0) {
        m.addSeparator();
        m.addSubMenu("Your sounds", user);
    }
    m.addSeparator();
    m.addItem(9001, "Save as ...");
    m.addItem(9002, "Import presets ...");
    m.addItem(9003, "Open the preset folder");
    m.addSeparator();
    proc.mpeSlide.addTo(m, 9100, true);
    juce::Component::SafePointer<Panel> self(this);
    m.showMenuAsync(juce::PopupMenu::Options(), [self](int r) {
        if (!self || r <= 0)
            return;
        auto &pr = self->proc;
        if (pr.mpeSlide.handle(r, 9100))
            return;
        if (r == 9001)
            self->saveDialog();
        else if (r == 9002) {
            self->chooser = std::make_unique<juce::FileChooser>("Import SAUNA presets", juce::File(), "*.sna");
            self->chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles |
                                           juce::FileBrowserComponent::canSelectMultipleItems,
                                       [self](const juce::FileChooser &fc) {
                                           if (!self)
                                               return;
                                           auto dir = SaunaProcessor::presetFolder();
                                           dir.createDirectory();
                                           for (auto &f : fc.getResults())
                                               f.copyFileTo(dir.getChildFile(f.getFileName()));
                                           self->proc.loadUserPresets();
                                       });
        } else if (r == 9003) {
            auto dir = SaunaProcessor::presetFolder();
            dir.createDirectory();
            dir.revealToUser();
        } else
            pr.setCurrentProgram(r - 1);
        self->shownAt = -10.0;
    });
}

void Panel::saveDialog()
{
    if (dialog != nullptr)
        return;
    auto *w = new juce::AlertWindow("Save the sound", "A name for it:", juce::MessageBoxIconType::NoIcon);
    w->addTextEditor("name", proc.getProgramName(proc.getCurrentProgram()));
    w->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    w->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    dialog = w;
    juce::Component::SafePointer<Panel> self(this);
    w->enterModalState(true, juce::ModalCallbackFunction::create([self, w](int r) {
                           if (self && r == 1)
                               self->proc.writePreset(w->getTextEditorContents("name"));
                       }),
                       true);
}

void Panel::pollAll()
{
    for (auto *l : live)
        l->poll();
}

void Panel::timerCallback()
{
    for (auto *l : live)
        l->poll();
    if (const int gen = sui::knobGeneration(); gen != knobGen) {   /* (better knob pictures made in the background) */
        knobGen = gen;
        for (auto *c : getChildren())
            c->repaint();
    }
    /* the background made anew at the window's size once the resizing has settled */
    const double now = juce::Time::getMillisecondCounterHiRes() * 0.001;
    if (lastResize > 0.0 && now - lastResize > 0.25) {
        lastResize = 0.0;
        bgScale[0] = bgScale[1] = 0.0f;
        repaint();
    }
}

void Panel::resized() { lastResize = juce::Time::getMillisecondCounterHiRes() * 0.001; }

/* the sections' names zoom (each section's area and its title) */
std::vector<szoom::Section> Panel::zoomSections()
{
    std::vector<szoom::Section> v;
    for (auto &s : MAIN_SEC)
        if (s.title[0]) {
            auto a = box(s.x0, s.y0, s.x1, s.y1);
            float w = sui::textWidth(sui::font(sui::Face::wide, 11.0f).withExtraKerningFactor(0.3f), s.title) + 24.0f;
            v.push_back({a, juce::Rectangle<float>(w, 18.0f).withCentre({a.getCentreX(), a.getY() + 12.0f})});
        }
    return v;
}

/* ------------------------------------------------------------------------------- the picture --- */
void Panel::paint(juce::Graphics &g)
{
    const int page = studio ? 1 : 0;
    const float sc = pixelScale(g);
    if (bg[page].isNull() || (bgScale[page] != sc && lastResize == 0.0)) {
        bg[page] = swtd::picture(juce::Image::RGB, (int)std::lround(W * sc), (int)std::lround(H * sc), true);
        juce::Graphics gg(bg[page]);
        gg.addTransform(juce::AffineTransform::scale(sc));
        renderBackground(gg, studio);
        bgScale[page] = sc;
    }
    g.drawImage(bg[page], getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
}

void Panel::renderBackground(juce::Graphics &g, bool studioPage)
{
    const float sc = juce::jlimit(1.0f, 2.0f, bgScale[studioPage ? 1 : 0] > 0 ? bgScale[studioPage ? 1 : 0] : 1.0f);
    /* the room behind it, the walnut cheeks */
    g.fillAll(juce::Colour(0xff0d0d0e));
    const auto face = box(110, 85, 2315, 1440);
    for (int s = 0; s < 2; s++) {
        auto r = s == 0 ? box(45, 70, 112, 1440) : box(2313, 70, 2380, 1440);
        auto wood = fb_art::woodCheek((int)r.getWidth(), (int)r.getHeight(), sc, s == 1, r.getX());
        g.drawImage(wood, r, juce::RectanglePlacement::stretchToFit);
    }
    g.setColour(sui::col::panel);
    g.fillRect(face);
    /* the frame: a grey band round the controls, the sections darker inside it */
    const auto frame = box(165, 155, 2265, 1340);
    g.setColour(sui::col::band);
    g.fillRoundedRectangle(frame, 12.0f * PX);
    auto plateIn = [&](juce::Rectangle<float> r) {
        g.setColour(sui::col::plate);
        g.fillRoundedRectangle(r, 14.0f * PX);
        g.setColour(juce::Colour(0x22000000));
        g.drawRoundedRectangle(r.reduced(0.6f), 14.0f * PX, 1.2f);
    };
    /* the band between the sections: the face showing through */
    g.setColour(sui::col::panel.brighter(0.02f));
    g.fillRoundedRectangle(frame.reduced(9.0f * PX), 10.0f * PX);
    const Sec *secs = studioPage ? STUDIO_SEC : MAIN_SEC;
    const int nsec = studioPage ? (int)std::size(STUDIO_SEC) : (int)std::size(MAIN_SEC);
    for (int i = 0; i < nsec; i++) {
        auto r = box(secs[i].x0, secs[i].y0, secs[i].x1, secs[i].y1);
        g.setColour(sui::col::band);
        g.fillRoundedRectangle(r.expanded(5.0f * PX), 16.0f * PX);
        plateIn(r);
    }
    /* the powder coat over face, band and plates alike (HOLYMOLY's pebbling, the lamp upper right mirrored in it),
       then the print on top */
    sui::powderCoat(g, face, bgScale[studioPage ? 1 : 0] > 0 ? bgScale[studioPage ? 1 : 0] : 1.0f, sui::col::panel, false);
    for (int i = 0; i < nsec; i++) {
        auto r = box(secs[i].x0, secs[i].y0, secs[i].x1, secs[i].y1);
        if (secs[i].title[0])
            sui::print(g, secs[i].title, juce::Rectangle<float>(r.getX(), r.getY() + 1.5f, r.getWidth(), 15.0f), 12.5f,
                       juce::Justification::centred, sui::col::print, 0.45f);
    }
    /* each knob's dial and name */
    auto dialFor = [&](const KnobAt &k) {
        auto c = at(k.x, k.y);
        sui::dial(g, c, k.d, k.d >= KD * 0.9f);
        if (k.name[0]) {
            const float off = k.d > KD * 1.1f ? 0.93f : 0.87f;   /* (the big MIX: its name closer) */
            sui::print(g, k.name, juce::Rectangle<float>(c.x - 62.0f, c.y - k.d * off - 6.0f, 124.0f, 12.0f), 9.5f,
                       juce::Justification::centred, sui::col::print, 0.1f);
        }
    };
    for (auto &k : COMMON_KNOBS)
        dialFor(k);
    for (int i = 0; i < 4; i++)
        dialFor({0, LFO_KX[i], 1235, LFO_KN[i], KD});
    if (!studioPage)
        for (auto &k : MAIN_KNOBS)
            dialFor(k);
    else {
        for (auto &k : STUDIO_KNOBS)
            dialFor(k);
        for (int c = 0; c < 6; c++)
            sui::print(g, MX_COL[c], juce::Rectangle<float>(at(mxX(c), 680).x - 50.0f, at(0, 680).y - 6.0f, 100.0f, 12.0f), 9.0f);
        for (int r = 0; r < 4; r++) {
            sui::print(g, MX_ROW[r], juce::Rectangle<float>(at(220, 0).x, at(0, mxY(r)).y - 6.0f, 80.0f, 12.0f), 9.0f,
                       juce::Justification::centredLeft);
            for (int c = 0; c < 6; c++)   /* bipolar: a tick at the middle */
                sui::dial(g, at(mxX(c), mxY(r)), KD_SMALL, false);
        }
        sui::print(g, "OUT OF THE BOX: PRESSURE AND BREATH BLOW, THE WHEEL OVERBLOWS, SLIDE BITES",
                   juce::Rectangle<float>(at(220, 1080).x, at(0, 1080).y - 6.0f, at(1200, 0).x - at(220, 0).x, 12.0f), 7.5f,
                   juce::Justification::centredLeft, sui::col::printDim, 0.05f);
    }
    /* the keys' names */
    auto keyName = [&](float x, float y, const char *n) {
        sui::print(g, n, juce::Rectangle<float>(at(x, y).x - 45.0f, at(x, y).y - KEY * 0.66f - 15.0f, 90.0f, 12.0f), 9.0f);
    };
    if (!studioPage) {
        keyName(1357, 320, "LEGATO");
        keyName(1316, 560, "MPE");
        keyName(1397, 560, "1-POLE");
        keyName(1030, 1020, "SPLIT");
        keyName(1133, 1020, "POLARITY");
        keyName(1030, 1250, "GLIDE");
        keyName(1133, 1250, "MODE");
        /* MODE's dots, as printed on the original */
        const char *dl[3] = {"MONO", "UNISON", "POLY"};
        const bool dots[3][2] = {{true, false}, {false, true}, {true, true}};
        for (int i = 0; i < 3; i++) {
            auto p = at(1095, 1140 + 16.0f * (float)i * 1.25f);
            for (int k = 0; k < 2; k++) {
                g.setColour(sui::col::print);
                auto e = juce::Rectangle<float>(5.0f, 5.0f).withCentre({p.x + 7.0f * (float)k, p.y});
                if (dots[i][k])
                    g.fillEllipse(e);
                else
                    g.drawEllipse(e, 0.9f);
            }
            sui::print(g, dl[i], juce::Rectangle<float>(p.x + 14.0f, p.y - 5.0f, 60.0f, 10.0f), 7.5f, juce::Justification::centredLeft);
        }
    } else {
        static const char *EXN[4] = {"STEAM", "REED", "JET", "LIPS"};
        for (int e = 0; e < 4; e++)
            keyName(250.0f + 125.0f * (float)e, 320, EXN[e]);
        keyName(1357, 560, "SYM B");
    }
    keyName(1280, 1020, "PLAY");
    keyName(1356, 1020, "TUNE");
    keyName(1432, 1020, "REVERB");
    keyName(1580, 395, "OG");
    keyName(1447, 1250, "SYNC");
    sui::print(g, "LFO SELECT", juce::Rectangle<float>(at(1322, 0).x - 50.0f, at(0, 1143).y - 6.0f, 100.0f, 12.0f), 9.5f);
    sui::print(g, "STUDIO", juce::Rectangle<float>(at(1868, 0).x - 40.0f, at(0, 560).y - KEY * 0.66f - 15.0f, 80.0f, 12.0f), 9.0f);
    sui::print(g, "PROGRAM", juce::Rectangle<float>(at(1737, 0).x - 50.0f, at(0, 618).y - 6.0f, 100.0f, 12.0f), 8.5f,
               juce::Justification::centred, sui::col::printDim);
    sui::print(g, "EXCITER", juce::Rectangle<float>(at(2000, 0).x - 50.0f, at(0, 618).y - 6.0f, 100.0f, 12.0f), 8.5f,
               juce::Justification::centred, sui::col::printDim);
    /* the logo: SAU solid, NA drawn in outline, as the original's lettering */
    {
        auto r = box(1590, 205, 2150, 290);
        auto f = sui::font(sui::Face::wide, r.getHeight() * 0.62f).withExtraKerningFactor(0.32f);
        juce::GlyphArrangement ga;
        ga.addLineOfText(f, "SAUNA", 0.0f, 0.0f);
        auto bb = ga.getBoundingBox(0, -1, true);
        const float x0 = r.getCentreX() - bb.getWidth() * 0.5f - bb.getX(), y0 = r.getCentreY() - bb.getCentreY();
        for (int i = 0; i < ga.getNumGlyphs(); i++) {
            juce::Path p;
            ga.getGlyph(i).createPath(p);
            p.applyTransform(juce::AffineTransform::translation(x0, y0));
            g.setColour(sui::col::print);
            if (i < 3)
                g.fillPath(p);
            else
                g.strokePath(p, juce::PathStrokeType(1.4f));
        }
    }
    /* the display's bezel */
    {
        auto o = box(1675, 318, 2065, 420);
        g.setColour(juce::Colour(0xff0a0b0c));
        g.fillRect(o.expanded(4.0f));
        g.setColour(juce::Colour(0x30ffffff));
        g.drawRect(o.expanded(4.0f), 0.8f);
    }
    /* the maker's tag, bottom right of the face */
    {
        auto tag = swtd::soft(juce::ImageCache::getFromMemory(BinaryData::swtdr34mztag_png, BinaryData::swtdr34mztag_pngSize));
        if (tag.isValid()) {
            auto r = box(2080, 1362, 2260, 1412);
            g.setOpacity(0.85f);
            g.drawImage(tag, r, juce::RectanglePlacement::centred);
            g.setOpacity(1.0f);
        }
    }
    /* dust between the parts, a few grains, never on them */
    {
        juce::Random rnd(4711);
        for (int i = 0; i < 160; i++) {
            juce::Point<float> p(face.getX() + rnd.nextFloat() * face.getWidth(), face.getY() + rnd.nextFloat() * face.getHeight());
            bool onPart = false;
            for (auto &k : MAIN_KNOBS)
                onPart |= p.getDistanceFrom(at(k.x, k.y)) < k.d * 0.75f;
            for (auto &k : COMMON_KNOBS)
                onPart |= p.getDistanceFrom(at(k.x, k.y)) < k.d * 0.75f;
            if (onPart)
                continue;
            float s = 0.25f + rnd.nextFloat() * 0.45f;
            g.setColour(juce::Colour(0xffcac5ba).withAlpha(0.18f + 0.3f * rnd.nextFloat()));
            g.fillEllipse(p.x - s, p.y - s, 2 * s, 2 * s);
        }
    }
}

/* ======================================================================================= editor === */
SaunaEditor::SaunaEditor(SaunaProcessor &p) : AudioProcessorEditor(&p), proc(p), panel(p)
{
    addAndMakeVisible(panel);
    panel.setBounds(0, 0, SaunaPanel::W, SaunaPanel::H);
    zoom.setSections(panel.zoomSections());
    const double W = SaunaPanel::W, H = SaunaPanel::H;
    auto area = juce::Rectangle<int>(0, 0, 1920, 1080);
    if (auto *d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        area = d->userArea;
    const double first = juce::jmin(1.0, 0.7 * area.getWidth() / W, 0.7 * area.getHeight() / H);
    const double last = winsize::last("SAUNA", -1.0);
    const auto sc = winmath::start(W, H, area.getWidth(), area.getHeight(), proc.uiScaleSet.load(), (double)proc.uiScale.load(), last > 0.0 ? last : first);
    setResizable(true, true);
    setResizeLimits((int)(W * 0.35), (int)(H * 0.35), (int)(W * sc.most), (int)(H * sc.most));
    getConstrainer()->setFixedAspectRatio(W / H);
    sized = true;
    setSize((int)std::lround(W * sc.start), (int)std::lround(H * sc.start));
    help.withManual(kManual, juce::String::fromUTF8("SAUNA"));
    addAndMakeVisible(help);
    help.kofiSide(-1);   /* Ko-fi left of the ?, inside the frame */
    help.place(0.905f, 0.145f, 0.017f);
    swtd::fitToScreen(*this);
    tips.setFinder([](juce::Component &c, juce::Point<int>) -> swtd::Found {
        if (auto *k = dynamic_cast<Knob *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<Key *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<ModeKey *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<LfoSelect *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<Encoder *>(&c)) return k->tip();
        if (auto *k = dynamic_cast<Oled *>(&c)) return k->tip();
        return {};
    });
    if (welcome::pending("SAUNA")) {
        welcome::Card::Info wi;
        wi.plugin = "SAUNA";
        wi.title = "SAUNA";
        wi.glow = sui::col::red;
        wi.signature = {"KESSELDRUCK", "HOT STONES", "AUFGUSS"};
        welcomeCard = std::make_unique<welcome::Card>(wi);
        welcomeCard->onClose = [sp = juce::Component::SafePointer<SaunaEditor>(this)] {
            if (sp != nullptr)
                sp->welcomeCard.reset();
        };
        addAndMakeVisible(*welcomeCard);
        welcomeCard->setBounds(getLocalBounds());
    }
}

/* the host's HiDPI scale (Cubase, Windows): the editor is drawn that much larger, so the largest size and the
   fit to the screen are worked out again with it, or the window and its resize corner end up off the screen */
void SaunaEditor::setScaleFactor(float newScale)
{
    AudioProcessorEditor::setScaleFactor(newScale);
    const double W = SaunaPanel::W, H = SaunaPanel::H;
    auto &ds = juce::Desktop::getInstance().getDisplays();
    const auto *d = isShowing() ? ds.getDisplayForRect(getScreenBounds()) : ds.getPrimaryDisplay();
    if (d != nullptr) {
        const double eff = juce::jmax(1.0, (double)newScale / juce::jmax(0.25, d->scale > 0.0 ? d->scale : 1.0));
        const auto a = d->userArea;
        const double most = juce::jmax(0.35, juce::jmin((a.getWidth() - 40.0) / W, (a.getHeight() - 90.0) / H) / eff);
        setResizeLimits((int)(W * 0.35), (int)(H * 0.35), (int)(W * most), (int)(H * most));
    }
    swtd::fitToScreen(*this);
}

void SaunaEditor::resized()
{
    if (welcomeCard != nullptr)
        welcomeCard->setBounds(getLocalBounds());
    help.kofiSide(-1);   /* Ko-fi left of the ?, inside the frame */
    help.place(0.905f, 0.145f, 0.017f);
    const float s = (float)getWidth() / (float)SaunaPanel::W;
    zoom.resized();
    if (!sized)
        return;
    proc.uiScale = s;
    proc.uiScaleSet = true;
    winsize::remember("SAUNA", (double)s);
}

namespace { struct UiKeep {
    juce::SharedResourcePointer<sui::Resources> r0;
};

} // namespace

juce::AudioProcessorEditor *SaunaProcessor::createEditor() {
    /* the drawn panel (knobs, keys, textures) kept while the plugin is loaded, not only while a window is open:
       closing and opening the editor draws nothing again (freed with this instance, on the message thread) */
    if (!uiKeep) uiKeep = std::make_shared<UiKeep>(); return new SaunaEditor(*this); }
