/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
/* The editor: SAUNA's panel as the original lays it out - ENVELOPE, GENERATOR, FEEDBACK, SATURATION, PATCH, DELAY BOX,
 * PLAY/TUNE, FILTER, VOICE, LFO, the REVERBERATOR and the display with its two encoders (PROGRAM, EXCITER). STUDIO
 * turns the left of the panel over to what the original has not: the exciters and their embouchure, bell, brassiness
 * and chiff, the pipe's diffusion and compensation, the expression matrix (wheel, pressure, breath, slide), vibrato and
 * the bend ranges. Drawn in units (1600 x 990), scaled to the window (drag the corner). */
#pragma once
#include "PluginProcessor.h"
#include "SectionZoom.h"
#include "TipsText.h"
#include "ManualText.h"
#include "Welcome.h"
#include "ui/SaunaUi.h"
#include "../common/SwtdPicture.h"

class SaunaPanel : public juce::Component, private juce::Timer
{
public:
    static constexpr int W = 1600, H = 990;
    explicit SaunaPanel(SaunaProcessor &);
    ~SaunaPanel() override;
    void paint(juce::Graphics &) override;
    void resized() override;

    SaunaProcessor &proc;
    juce::RangedAudioParameter *param(int i) const;
    std::vector<szoom::Section> zoomSections();

    /* the display */
    void touch(int param);                   /* a control in hand: its value on the display */
    void showLfo();
    void programMenu();
    void stepProgram(int d);
    void stepExciter(int d);
    void setStudio(bool on);
    void pollAll();   /* (the snapshot tool: everything read once) */
    bool studio = false;
    int lfoSel = 0;                          /* LFO SELECT: which of the five the LFO knobs set */
    int shownParam = -1;
    double shownAt = -10.0;
    bool lfoShown = false;

    struct Live {
        virtual ~Live() = default;
        virtual void poll() = 0;
    };

private:
    void timerCallback() override;
    void build();
    void renderBackground(juce::Graphics &, bool studioPage);
    juce::Image bg[2];
    float bgScale[2] = {0.0f, 0.0f};
    double lastResize = 0.0;
    int knobGen = -1;
    std::vector<std::unique_ptr<juce::Component>> mainParts, studioParts, commonParts;
    std::vector<Live *> live;
    template <class T, class... A> T *add(std::vector<std::unique_ptr<juce::Component>> &into, A &&...a);
    void saveDialog();
    juce::Component::SafePointer<juce::AlertWindow> dialog;
    std::unique_ptr<juce::FileChooser> chooser;
};

class SaunaEditor : public juce::AudioProcessorEditor
{
public:
    explicit SaunaEditor(SaunaProcessor &);
    void resized() override;
    void setScaleFactor(float newScale) override;
    bool sized = false;

private:
    SaunaProcessor &proc;
    juce::SharedResourcePointer<sui::Resources> resources;   // (before the panel: let go after it)
    SaunaPanel panel;
    szoom::Driver zoom{*this, panel, (float)SaunaPanel::W, (float)SaunaPanel::H, sui::col::red, sui::col::print, nullptr};
    swtd::Tips tips{this, "sauna", kTips};
    swtd::ValueEntry values{this, tips};
    swtd::HelpButton help{"sauna"};
    std::unique_ptr<welcome::Card> welcomeCard;   /* (the first start: the welcome card over everything) */
    swtd::SoftWindow softWindow{*this};          /* Windows: drawn in software (SwtdPicture.h) */
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SaunaEditor)
};
