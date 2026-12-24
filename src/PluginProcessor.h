/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
/* SAUNA as a plugin (VST3, AU on the Mac, LV2 on Linux) and a standalone app: the engine (dsp/sauna.h), all its
 * parameters for the host, the programs (Init and the SIGNATURE sounds, then your own: files in
 * Documents/SAUNA/Presets), MIDI in with MPE (channel 1 the master, 2-16 one note each: bend, pressure, slide). */
#pragma once
#include <memory>
#include <array>
#include <atomic>
#include "../common/SwtdSlide.h"
#include <juce_audio_utils/juce_audio_utils.h>
#include "sauna.h"
#include "SwtdMidiLearn.h"
#include "SwtdRemote.h"

class SaunaProcessor : public juce::AudioProcessor, public swtd::MidiLearnHost
{
public:
    swtd::MpeSlide mpeSlide;                     /* MPE slide: UP ONLY / AROUND KNOB / OFF, its depth (saved with the project) */
    std::shared_ptr<void> uiKeep;   /* (the editor's drawn parts, see createEditor) */
private:
public:
    swtd::MidiLearn midiLearn;                   /* the plugin's own MIDI learn (saved with the project) */
    swtd::MidiLearn &getMidiLearn() override { return midiLearn; }
    SaunaProcessor();
    ~SaunaProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout &layouts) const override;
    void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;

    juce::AudioProcessorEditor *createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "SAUNA"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 30.0; }

    /* a VST3 host sizes its program list when the plugin opens: it is told a fixed number of slots */
    static constexpr int HOST_PROGRAMS = 1024;
    int getNumPrograms() override { return wrapperType == wrapperType_VST3 ? juce::jmax(HOST_PROGRAMS, programCount()) : programCount(); }
    int programCount() const { return sna::numPresets() + (int)userPresets.size(); }
    int getCurrentProgram() override { return program; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String &) override {}

    void getStateInformation(juce::MemoryBlock &destData) override;
    void setStateInformation(const void *data, int sizeInBytes) override;

    struct UserPreset {
        juce::String name;
        std::vector<float> v;
    };
    std::vector<UserPreset> userPresets;
    std::vector<juce::String> userCategories;
    static juce::File presetFolder();
    void loadUserPresets();
    int writePreset(const juce::String &name);   /* the sound as it is, under this name: its program number */

    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static juce::String paramId(int i) { return sna::PARAMS[i].id; }

    /* for the panel */
    std::atomic<float> meterL{0.0f}, meterR{0.0f};
    std::atomic<int> voices{0};
    std::atomic<bool> playHeld{false};          /* PLAY: the patch sounds without a keyboard (C3) */
    std::atomic<float> uiScale{0.8f};
    std::atomic<bool> uiScaleSet{false};
    std::atomic<bool> welcomed{false};          /* (the welcome card shown once) */

    swtd::remote::Remote remote{"SAUNA", juce::Colour(0xffff3b30), this};

private:
    sna::Engine engine;
    std::vector<std::atomic<float> *> raw;
    float sent[sna::NPARAMS] = {};
    bool fresh = true, playing = false;
    int program = 0;
    void handleMidi(const juce::MidiMessage &m);
    void setupRemote();

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(SaunaProcessor)
};
