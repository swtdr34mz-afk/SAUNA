/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 swtdr34mz (SAUNA) */
#include "PluginProcessor.h"
#include "Welcome.h"
#include "SwtdFolder.h"
#include "SwtdPresets.h"

using namespace sna;

juce::AudioProcessorValueTreeState::ParameterLayout SaunaProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int i = 0; i < NPARAMS; i++) {
        const ParamDef &d = PARAMS[i];
        juce::ParameterID pid{d.id, 1};
        if (d.kind == S) {
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid, d.name, juce::StringArray{"OFF", "ON"}, d.def >= 0.5f ? 1 : 0));
        } else if (d.kind == I) {
            juce::StringArray ch;
            for (int k = (int)d.min; k <= (int)d.max; k++) {
                char t[32];
                paramText(i, (float)k, t, sizeof t);
                ch.add(t);
            }
            layout.add(std::make_unique<juce::AudioParameterChoice>(pid, d.name, ch, (int)d.def));
        } else {
            layout.add(std::make_unique<juce::AudioParameterFloat>(
                pid, d.name, juce::NormalisableRange<float>(d.min, d.max), d.def,
                juce::AudioParameterFloatAttributes().withStringFromValueFunction([i](float v, int) {
                    char t[32];
                    paramText(i, v, t, sizeof t);
                    return juce::String(t);
                })));
        }
    }
    return layout;
}

SaunaProcessor::SaunaProcessor()
    : AudioProcessor(BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "SAUNA", createLayout())
{
    for (int i = 0; i < NPARAMS; i++)
        raw.push_back(apvts.getRawParameterValue(paramId(i)));
    welcome::firstRun("SAUNA", false);   /* (a new instrument: everyone is a new player, the card once) */
    loadUserPresets();
    setCurrentProgram(1);   /* (KESSELDRUCK, the first SIGNATURE sound, when the plugin opens) */
    setupRemote();
}

/* the phone remote: the main sound controls and the presets */
void SaunaProcessor::setupRemote()
{
    using K = swtd::remote::Kind;
    for (auto [id, label, group] : {std::tuple{"s_mix", "DC/Noise", "STEAM"}, {"s_gain", "Gain", "STEAM"}, {"n_cut", "Cutoff", "STEAM"},
                                    {"p_push", "Push", "PIPE"}, {"p_decay", "Decay", "PIPE"}, {"p_sat", "Soft/Hard", "PIPE"},
                                    {"p_stiff", "Harmonics", "PIPE"}, {"p_lpf", "Lowpass", "PIPE"}, {"p_hpf", "Highpass", "PIPE"},
                                    {"p_emb", "Embouchure", "PIPE"}, {"r_mix", "Reverb Mix", "REVERB"}, {"r_size", "Size", "REVERB"},
                                    {"master", "Volume", "REVERB"}})
        remote.addParam(id, label, group, K::knob);
    remote.setPresetHooks([this](int d) {
                              const int n = programCount();
                              if (n > 0)
                                  setCurrentProgram((juce::jlimit(0, n - 1, program) + d + n) % n);
                          },
                          [this] { return getProgramName(program); });
    remote.start();
}

/* ----------------------------------------------------------------------------------- programs --- */
juce::File SaunaProcessor::presetFolder() { return swtd::folder::of("SAUNA").getChildFile("Presets"); }

void SaunaProcessor::loadUserPresets()
{
    userPresets.clear();
    userCategories.clear();
    for (auto &f : swtd::presets::files(presetFolder(), "*.sna"))
        if (auto xml = juce::XmlDocument::parse(f)) {
            if (!xml->hasTagName("SAUNAPRESET"))
                continue;
            UserPreset u;
            u.name = xml->getStringAttribute("name", f.getFileNameWithoutExtension());
            u.v.resize(NPARAMS);
            for (int i = 0; i < NPARAMS; i++)   /* (a parameter the file lacks: its default; OG: on, the sound it was made with) */
                u.v[(size_t)i] = juce::jlimit(PARAMS[i].min, PARAMS[i].max,
                                              (float)xml->getDoubleAttribute(PARAMS[i].id, i == P_OG ? 1.0 : PARAMS[i].def));
            userPresets.push_back(std::move(u));
            userCategories.push_back(swtd::presets::categoryOf(f, presetFolder()));
        }
}

int SaunaProcessor::writePreset(const juce::String &name)
{
    auto clean = name.trim().toUpperCase().substring(0, 18);
    if (clean.isEmpty())
        return -1;
    juce::XmlElement xml("SAUNAPRESET");
    xml.setAttribute("name", clean);
    xml.setAttribute("version", 1);
    for (int i = 0; i < NPARAMS; i++)
        xml.setAttribute(PARAMS[i].id, raw[(size_t)i]->load());
    auto folder = presetFolder();
    folder.createDirectory();
    if (!xml.writeTo(folder.getChildFile(juce::File::createLegalFileName(clean) + ".sna")))
        return -1;
    loadUserPresets();
    for (size_t i = 0; i < userPresets.size(); i++)
        if (userPresets[i].name == clean) {
            program = numPresets() + (int)i;
            updateHostDisplay(ChangeDetails().withProgramChanged(true));
            return program;
        }
    return -1;
}

void SaunaProcessor::setCurrentProgram(int index)
{
    std::vector<float> v((size_t)NPARAMS);
    if (index >= 0 && index < numPresets())
        presetValues(index, v.data());
    else if (index >= numPresets() && index < programCount())
        v = userPresets[(size_t)(index - numPresets())].v;
    else
        return;
    program = index;
    for (int i = 0; i < NPARAMS; i++)
        if (auto *p = apvts.getParameter(paramId(i)))
            p->setValueNotifyingHost(p->convertTo0to1(v[(size_t)i]));
}

const juce::String SaunaProcessor::getProgramName(int index)
{
    if (index >= 0 && index < numPresets())
        return presetName(index);
    if (index >= numPresets() && index < programCount())
        return userPresets[(size_t)(index - numPresets())].name;
    return {};
}

/* -------------------------------------------------------------------------------------- audio --- */
bool SaunaProcessor::isBusesLayoutSupported(const BusesLayout &layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void SaunaProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    engine.prepare(sampleRate, juce::jmax(16, samplesPerBlock));
    setLatencySamples(engine.latency());
    fresh = true;
}

/* MIDI: JUCE's channels 1-16 are the engine's 0-15 (with MPE on, channel 1 is the master, the others one note each) */
void SaunaProcessor::handleMidi(const juce::MidiMessage &m)
{
    /* a learned CC comes first (the fixed CCs below skip it); an MPE note's own CCs stay the note's */
    if (midiLearn.handle(m, *this, false))
        return;
    const int ch = juce::jlimit(0, 15, m.getChannel() - 1);
    if (m.isNoteOn())
        engine.noteOn(ch, m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())
        engine.noteOff(ch, m.getNoteNumber());
    else if (m.isPitchWheel())
        engine.pitchBend(ch, (float)(m.getPitchWheelValue() - 8192) / 8192.0f);
    else if (m.isChannelPressure())
        engine.pressure(ch, (float)m.getChannelPressureValue() / 127.0f);
    else if (m.isAftertouch())
        engine.polyPressure(ch, m.getNoteNumber(), (float)m.getAfterTouchValue() / 127.0f);
    else if (m.isAllNotesOff() || m.isAllSoundOff())
        engine.allNotesOff();
    else if (m.isController()) {
        float v = (float)m.getControllerValue() / 127.0f;
        if (m.getControllerNumber() == 74 && ch != 0 && raw[V_MPE]->load() > 0.5f)
            v = mpeSlide.map(v);   /* (MPE: a note's slide as MPE SLIDE says - UP ONLY: 0 = no change) */
        if (m.getControllerNumber() == 121)
            engine.controller(ch, 64, 0.0f);   /* (all controllers back: the pedal is up) */
        engine.controller(ch, m.getControllerNumber(), v);
    }
}

void SaunaProcessor::processBlock(juce::AudioBuffer<float> &buffer, juce::MidiBuffer &midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int c = 2; c < buffer.getNumChannels(); c++)
        buffer.clear(c, 0, n);
    float *L = buffer.getWritePointer(0), *R = buffer.getWritePointer(buffer.getNumChannels() > 1 ? 1 : 0);
    for (int i = 0; i < NPARAMS; i++) {
        float v = raw[(size_t)i]->load();
        if (fresh || v != sent[i]) {
            engine.setParam(i, v);
            sent[i] = v;
        }
    }
    fresh = false;
    if (auto *ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (auto bpm = pos->getBpm())
                engine.setTempo(*bpm);
    /* PLAY: a C3 held from the panel */
    const bool want = playHeld.load();
    if (want != playing) {
        playing = want;
        if (want)
            engine.noteOn(0, 60, 0.8f);
        else
            engine.noteOff(0, 60);
    }
    int done = 0;
    for (const auto meta : midi) {
        int at = juce::jlimit(0, n, meta.samplePosition);
        if (at > done) {
            engine.render(L + done, R + done, at - done);
            done = at;
        }
        handleMidi(meta.getMessage());
    }
    if (n > done)
        engine.render(L + done, R + done, n - done);
    midi.clear();
    /* the meters: peaks, falling */
    float pl = 0.0f, pr = 0.0f;
    for (int i = 0; i < n; i++) {
        pl = juce::jmax(pl, std::abs(L[i]));
        pr = juce::jmax(pr, std::abs(R[i]));
    }
    meterL = juce::jmax(pl, meterL.load() * 0.9f);
    meterR = juce::jmax(pr, meterR.load() * 0.9f);
    voices = engine.activeVoices();
}

/* -------------------------------------------------------------------------------------- state --- */
void SaunaProcessor::getStateInformation(juce::MemoryBlock &destData)
{
    auto state = apvts.copyState();
    mpeSlide.save(state);
    state.setProperty("program", program, nullptr);
    state.setProperty("programName", getProgramName(program), nullptr);   /* (found by name if the list changed) */
    state.setProperty("uiScale", uiScale.load(), nullptr);
    state.setProperty("uiScaleSet", uiScaleSet.load(), nullptr);
    midiLearn.save(state, *this);
    if (auto xml = state.createXml())
        copyXmlToBinary(*xml, destData);
}

void SaunaProcessor::setStateInformation(const void *data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            auto state = juce::ValueTree::fromXml(*xml);
            mpeSlide.load(state);
            program = juce::jlimit(0, juce::jmax(0, programCount() - 1), (int)state.getProperty("program", 0));
            if (state.hasProperty("programName")) {   /* (a preset added or removed keeps the right one) */
                const auto want = state.getProperty("programName").toString();
                if (getProgramName(program) != want)
                    for (int i = 0; i < programCount(); i++)
                        if (getProgramName(i) == want) {
                            program = i;
                            break;
                        }
            }
            state.removeProperty("programName", nullptr);
            program = juce::jlimit(0, juce::jmax(0, programCount() - 1), program);   /* (never past the list: COMPARE reads it) */
            uiScale = juce::jlimit(0.3f, 2.0f, (float)state.getProperty("uiScale", 0.8f));
            uiScaleSet = (bool)state.getProperty("uiScaleSet", false);
            midiLearn.load(state, *this);
            /* a project from before the OG key keeps the sound it was made with: OG on */
            if (!state.getChildWithProperty("id", PARAMS[P_OG].id).isValid()) {
                juce::ValueTree og("PARAM");
                og.setProperty("id", PARAMS[P_OG].id, nullptr);
                og.setProperty("value", 1.0f, nullptr);
                state.appendChild(og, nullptr);
            }
            apvts.replaceState(state);
        }
}

juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new SaunaProcessor(); }
