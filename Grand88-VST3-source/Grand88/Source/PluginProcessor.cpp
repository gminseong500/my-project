#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    struct Preset { const char* name; float vol, tone, rev, width, rel, touch; };
    const Preset presets[] = {
        { "Concert Grand",  0.80f,  0.0f, 0.28f, 0.60f, 0.25f, 1.0f },
        { "Bright Pop",     0.80f,  4.5f, 0.15f, 0.75f, 0.18f, 0.8f },
        { "Soft Felt",      0.85f, -9.0f, 0.35f, 0.45f, 0.50f, 1.3f },
        { "Cathedral Hall", 0.75f, -2.0f, 0.75f, 0.90f, 0.60f, 1.0f },
        { "Dry Studio",     0.80f,  1.0f, 0.00f, 0.50f, 0.15f, 1.0f },
    };
    constexpr int numPresets = (int) (sizeof (presets) / sizeof (presets[0]));

    juce::AudioParameterFloatAttributes fmt (std::function<juce::String (float, int)> f)
    {
        return juce::AudioParameterFloatAttributes().withStringFromValueFunction (std::move (f));
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout Grand88AudioProcessor::createLayout()
{
    using P = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> ps;

    ps.push_back (std::make_unique<P> (juce::ParameterID { "vol", 1 }, "Volume", R (0.0f, 1.0f), 0.8f,
        fmt ([] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + "%"; })));
    ps.push_back (std::make_unique<P> (juce::ParameterID { "tone", 1 }, "Tone", R (-12.0f, 6.0f), 0.0f,
        fmt ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " dB"; })));
    ps.push_back (std::make_unique<P> (juce::ParameterID { "rev", 1 }, "Reverb", R (0.0f, 1.0f), 0.28f,
        fmt ([] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + "%"; })));
    ps.push_back (std::make_unique<P> (juce::ParameterID { "width", 1 }, "Stereo Width", R (0.0f, 1.0f), 0.6f,
        fmt ([] (float v, int) { return juce::String (juce::roundToInt (v * 100)) + "%"; })));
    ps.push_back (std::make_unique<P> (juce::ParameterID { "rel", 1 }, "Release", R (0.05f, 1.5f), 0.25f,
        fmt ([] (float v, int) { return juce::String (v, 2) + " s"; })));
    ps.push_back (std::make_unique<P> (juce::ParameterID { "touch", 1 }, "Touch", R (0.4f, 2.2f), 1.0f,
        fmt ([] (float v, int) { return v < 0.85f ? juce::String ("Light") : v > 1.25f ? juce::String ("Heavy") : juce::String ("Normal"); })));
    ps.push_back (std::make_unique<P> (juce::ParameterID { "tune", 1 }, "Tuning A4", R (430.0f, 450.0f), 440.0f,
        fmt ([] (float v, int) { return juce::String (v, 1) + " Hz"; })));

    return { ps.begin(), ps.end() };
}

Grand88AudioProcessor::Grand88AudioProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Grand88", createLayout())
{
    pVol   = apvts.getRawParameterValue ("vol");
    pTone  = apvts.getRawParameterValue ("tone");
    pRev   = apvts.getRawParameterValue ("rev");
    pWidth = apvts.getRawParameterValue ("width");
    pRel   = apvts.getRawParameterValue ("rel");
    pTouch = apvts.getRawParameterValue ("touch");
    pTune  = apvts.getRawParameterValue ("tune");
}

Grand88AudioProcessor::~Grand88AudioProcessor()
{
    engine.stopRendering();
}

void Grand88AudioProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    sampleRate = sr;
    engine.prepare (sr);               // renders the 88 x 3 note tables in the background
    for (auto& b : shelf)   b.reset();
    for (auto& b : lowpass) b.reset();
    lastTone = 1000.0f;                // force filter update

    juce::Reverb::Parameters rp;
    rp.roomSize = 0.84f; rp.damping = 0.45f; rp.wetLevel = 0.33f; rp.dryLevel = 0.0f; rp.width = 1.0f;
    reverb.setParameters (rp);
    reverb.setSampleRate (sr);
    reverb.reset();
    wetBuffer.setSize (2, samplesPerBlock);

    masterGain.reset (sr, 0.03); wetGain.reset (sr, 0.03); dryGain.reset (sr, 0.03);
    const float v = pVol->load(), r = pRev->load();
    masterGain.setCurrentAndTargetValue (v * v * 1.1f);
    wetGain.setCurrentAndTargetValue (r * 0.6f);
    dryGain.setCurrentAndTargetValue (1.0f - r * 0.25f);
    keyboardState.reset();
}

void Grand88AudioProcessor::releaseResources()
{
    engine.allNotesOff();
}

bool Grand88AudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void Grand88AudioProcessor::updateTone (float toneDb)
{
    if (std::abs (toneDb - lastTone) < 0.01f) return;
    lastTone = toneDb;
    const double lpFreq = toneDb < 0 ? 18000.0 * std::pow (2.0, toneDb / 2.4) : 19000.0;
    for (int c = 0; c < 2; ++c)
    {
        shelf[c].highShelf (sampleRate, 2800.0, toneDb);
        lowpass[c].lowPass (sampleRate, lpFreq, 0.5);
    }
}

void Grand88AudioProcessor::handleMidi (const juce::MidiMessage& m)
{
    if (m.isNoteOn())                         engine.noteOn (m.getNoteNumber(), m.getFloatVelocity());
    else if (m.isNoteOff())                   engine.noteOff (m.getNoteNumber());
    else if (m.isSustainPedalOn())            midiSustain = true;
    else if (m.isSustainPedalOff())           midiSustain = false;
    else if (m.isAllNotesOff() || m.isAllSoundOff()) { midiSustain = false; engine.allNotesOff(); }

    if (m.isSustainPedalOn() || m.isSustainPedalOff())
        engine.setSustain (midiSustain || uiSustain.load());
}

void Grand88AudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    // on-screen keyboard -> MIDI
    keyboardState.processNextMidiBuffer (midi, 0, n, true);

    grand88::Params p;
    p.release = pRel->load(); p.touch = pTouch->load(); p.width = pWidth->load(); p.tuneA4 = pTune->load();
    engine.setParams (p);
    engine.setSustain (midiSustain || uiSustain.load());
    updateTone (pTone->load());

    const float vol = pVol->load(), rev = pRev->load();
    masterGain.setTargetValue (vol * vol * 1.1f);
    wetGain.setTargetValue (rev * 0.6f);
    dryGain.setTargetValue (1.0f - rev * 0.25f);

    float* L = buffer.getWritePointer (0);
    float* R = buffer.getWritePointer (1);

    // sample-accurate MIDI
    int pos = 0;
    for (const auto meta : midi)
    {
        const int s = juce::jlimit (0, n, meta.samplePosition);
        if (s > pos) { engine.render (L + pos, R + pos, s - pos); pos = s; }
        handleMidi (meta.getMessage());
    }
    if (pos < n) engine.render (L + pos, R + pos, n - pos);

    // tone
    for (int i = 0; i < n; ++i)
    {
        L[i] = lowpass[0].process (shelf[0].process (L[i]));
        R[i] = lowpass[1].process (shelf[1].process (R[i]));
    }

    // reverb send
    if (wetBuffer.getNumSamples() < n) wetBuffer.setSize (2, n, false, false, true);
    wetBuffer.copyFrom (0, 0, buffer, 0, 0, n);
    wetBuffer.copyFrom (1, 0, buffer, 1, 0, n);
    reverb.processStereo (wetBuffer.getWritePointer (0), wetBuffer.getWritePointer (1), n);
    const float* wl = wetBuffer.getReadPointer (0);
    const float* wr = wetBuffer.getReadPointer (1);

    // mix, master, soft limiter
    auto limit = [] (float x)
    {
        const float a = std::abs (x);
        if (a < 0.8f) return x;
        return std::copysign (0.8f + 0.2f * std::tanh ((a - 0.8f) / 0.2f), x);
    };
    float peak = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = masterGain.getNextValue(), w = wetGain.getNextValue(), d = dryGain.getNextValue();
        L[i] = limit ((L[i] * d + wl[i] * w) * g);
        R[i] = limit ((R[i] * d + wr[i] * w) * g);
        peak = std::max (peak, std::max (std::abs (L[i]), std::abs (R[i])));
    }

    level.store (std::max (peak, level.load() * 0.9f));
    sustainShown.store (engine.isSustainDown());
    voicesShown.store (engine.activeVoices());
    midi.clear();
}

int Grand88AudioProcessor::getNumPrograms() { return numPresets; }

const juce::String Grand88AudioProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, numPresets) ? juce::String (presets[index].name) : juce::String();
}

void Grand88AudioProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, numPresets)) return;
    currentProgram = index;
    const auto& pr = presets[index];
    auto set = [this] (const char* id, float v)
    {
        if (auto* prm = apvts.getParameter (id))
            prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };
    set ("vol", pr.vol); set ("tone", pr.tone); set ("rev", pr.rev);
    set ("width", pr.width); set ("rel", pr.rel); set ("touch", pr.touch);
}

void Grand88AudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void Grand88AudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessorEditor* Grand88AudioProcessor::createEditor()
{
    return new Grand88AudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new Grand88AudioProcessor();
}
