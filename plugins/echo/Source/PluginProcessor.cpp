#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace echo
{

namespace
{
    /** Settings are worked out again this often, so the LFOs move smoothly. */
    constexpr int subBlock = 32;

    float gainOrOff (float db, float off)   { return db <= off + 0.1f ? 0.0f : juce::Decibels::decibelsToGain (db); }
}

Processor::Processor()
    : PresetProcessor (BusesProperties().withInput ("Input", juce::AudioChannelSet::stereo(), true).withOutput ("Output", juce::AudioChannelSet::stereo(), true),
                       "Echo", createLayout(), getPresets(), false)
{
    // The first delay's controls, kept for the songs that use them, set the full delay's.
    alias (id::mode, id::routing);
    alias (id::division, id::note, [] (float index) { return static_cast<float> (gkp::dsp::findNote (gkp::dsp::divisionNames()[juce::roundToInt (index)])); });
    alias (id::timeMs, id::freeMs);
    alias (id::feedback, id::feedbackLevel);

    for (size_t t = 1; t < lfoTargets.size(); ++t)
        targetParameters[t] = state.getParameter (lfoTargets[t]);
}

void Processor::prepareToPlay (double rate, int)
{
    sampleRate = rate;
    delay.prepare (rate);

    for (int n = 0; n < 2; ++n)
        lfos[n].reset (n * 0.25);
}

Settings Processor::settingsFor (double bpm, double beatsPerBar, std::array<LfoControls, 2>& lfoControls)
{
    using gkp::dsp::noteSeconds;
    const auto note = [&] (const juce::String& param) { return static_cast<float> (noteSeconds (getIndex (param), bpm, beatsPerBar)); };

    for (int n = 0; n < 2; ++n)
    {
        auto& c = lfoControls[static_cast<size_t> (n)];
        c.target = getIndex (id::lfoTarget (n));
        c.shape = getIndex (id::lfoShape (n));
        c.depth = get (id::lfoDepth (n));
        c.synced = getBool (id::lfoSync (n));
        c.period = c.synced ? note (id::lfoNote (n)) : 1.0f / std::max (0.001f, get (id::lfoRate (n)));
    }

    Settings s;
    const auto sync = getBool (id::sync);
    s.mode = getIndex (id::routing);
    s.timeSeconds = sync ? note (id::note) : get (id::freeMs) * 0.001f;
    s.rightSeconds = sync ? note (id::noteRight) : get (id::freeMsRight) * 0.001f;
    s.link = getBool (id::link);
    s.ratio = get (id::ratio);
    s.feedback = get (id::feedbackLevel);
    s.crossfeed = get (id::crossfeed);
    s.lowCut = get (id::lowCut);
    s.highCut = get (id::highCut);
    s.saturation = get (id::saturation);
    s.wow = get (id::wow);
    s.wowRate = getBool (id::wowSync) ? 1.0f / note (id::wowNote) : get (id::wowRate);
    s.diffusion = get (id::diffusion);
    s.duck = get (id::duck);
    s.width = get (id::width);
    s.freeze = getBool (id::freeze);
    s.mix = get (id::mix);

    s.timeChange = getIndex (id::timeChange);
    s.character = getIndex (id::character);
    s.age = get (id::age);
    s.flutter = get (id::flutter);
    s.filter = getIndex (id::filter);
    s.resonance = get (id::resonance);
    s.bellFreq = get (id::bellFreq);
    s.bellGain = get (id::bellGain);
    s.drive = getIndex (id::drive);
    s.diffusionSize = get (id::diffusionSize);
    s.pitch = get (id::pitch);
    s.reverse = getBool (id::reverse);
    s.duckThreshold = gainOrOff (get (id::duckThreshold), -60);
    s.duckRelease = getBool (id::duckSync) ? note (id::duckNote) : get (id::duckRelease) * 0.001f;
    s.gate = gainOrOff (get (id::gate), -80);
    s.taps = getIndex (id::taps);
    s.tapSeconds = note (id::tapNote);
    s.groove = get (id::groove);
    s.feel = get (id::feel);
    s.taper = get (id::taper);
    s.spread = get (id::spread);

    for (int t = 0; t < maxTaps; ++t)
    {
        const auto i = static_cast<size_t> (t);
        s.tapLevel[i] = get (id::tapLevel (t));
        s.tapPan[i] = get (id::tapPan (t));
        s.tapTone[i] = get (id::tapTone (t));
    }

    return s;
}

void Processor::modulate (Settings& s, const std::array<LfoControls, 2>& controls, double bpm, std::optional<double> beat, int samples)
{
    // What each target moves, after "None" and "Time" (lfoTargets' order).
    static constexpr float Settings::* fields[] { &Settings::feedback, &Settings::lowCut, &Settings::highCut, &Settings::saturation, &Settings::wow,
                                                  &Settings::diffusion, &Settings::pitch, &Settings::crossfeed, &Settings::width, &Settings::mix };

    for (size_t n = 0; n < 2; ++n)
    {
        const auto& c = controls[n];
        auto& lfo = lfos[n];

        if (c.synced && beat)
        {
            const auto beats = c.period * bpm / 60.0;
            lfo.phase = gkp::dsp::wrap (*beat / beats - samples / (c.period * sampleRate));
        }

        const auto value = lfo.next (samples / (c.period * sampleRate), c.shape) * c.depth;

        if (c.target == 1)
        {
            s.timeSeconds *= 1 + 0.5f * value;
            s.rightSeconds *= 1 + 0.5f * value;
        }
        else if (c.target >= 2 && c.target < static_cast<int> (lfoTargets.size()) + 1)
        {
            const auto t = static_cast<size_t> (c.target - 1);

            if (auto* p = targetParameters[t])
            {
                auto& field = s.*fields[t - 1];
                field = p->convertFrom0to1 (juce::jlimit (0.0f, 1.0f, p->convertTo0to1 (field) + value));
            }
        }
    }
}

void Processor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    if (buffer.getNumChannels() == 0)
        return;

    // The tempo and the bar where this block plays, every block, so the times follow the song.
    double tempo = 120, beatsPerBar = 4;
    std::optional<double> beat;

    if (auto* head = getPlayHead())
    {
        if (auto position = head->getPosition())
        {
            if (auto bpm = position->getBpm())
                tempo = *bpm > 20 ? *bpm : 120.0;

            if (auto signature = position->getTimeSignature(); signature && signature->denominator > 0)
                beatsPerBar = signature->numerator * 4.0 / signature->denominator;

            if (auto ppq = position->getPpqPosition(); ppq && position->getIsPlaying())
                beat = *ppq;
        }
    }

    auto* left = buffer.getWritePointer (0);
    auto* right = buffer.getWritePointer (buffer.getNumChannels() > 1 ? 1 : 0);
    const auto numSamples = buffer.getNumSamples();

    std::array<LfoControls, 2> lfoControls;
    const auto base = settingsFor (tempo, beatsPerBar, lfoControls);
    const auto modulated = (std::abs (lfoControls[0].depth) > 0 && lfoControls[0].target > 0)
                        || (std::abs (lfoControls[1].depth) > 0 && lfoControls[1].target > 0);

    for (int start = 0; start < numSamples; start += subBlock)
    {
        const auto n = std::min (subBlock, numSamples - start);
        const auto at = beat ? std::optional<double> (*beat + start / sampleRate * tempo / 60) : std::nullopt;
        auto s = base;
        modulate (s, lfoControls, tempo, at, n);

        // Without an LFO moving anything, the settings are the block's: set once.
        if (modulated || start == 0)
            delay.setSettings (s);

        if (start == 0)
        {
            timeSeconds = s.timeSeconds;
            tapSeconds = s.tapSeconds;
        }

        for (int i = start; i < start + n; ++i)
        {
            float l = left[i], r = right[i];
            delay.process (l, r);
            left[i] = l;
            right[i] = r;
        }
    }

    inputLevel = delay.inputLevel();
    writeScope (buffer);
}

juce::AudioProcessorEditor* Processor::createEditor()
{
    return new Editor (*this);
}

} // namespace echo

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new echo::Processor();
}
