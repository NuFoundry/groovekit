#include "Presets.h"

namespace gkp
{

struct PresetProcessor::Alias : public juce::AudioProcessorValueTreeState::Listener, private juce::AsyncUpdater
{
    PresetProcessor& owner;
    juce::String from, to;
    std::function<float (float)> convert;

    Alias (PresetProcessor& o, juce::String f, juce::String t, std::function<float (float)> c)
        : owner (o), from (std::move (f)), to (std::move (t)), convert (std::move (c)) {}

    void parameterChanged (const juce::String&, float value) override
    {
        if (! owner.restoring)
            forward (value);
    }

    void forward (float value)
    {
        if (auto* target = owner.state.getParameter (to))
            target->setValueNotifyingHost (target->convertTo0to1 (convert ? convert (value) : value));

        // A host doesn't hear of changes made while it's setting a parameter or loading a state:
        // told again a moment later, it does.
        triggerAsyncUpdate();
    }

    void handleAsyncUpdate() override
    {
        if (auto* target = owner.state.getParameter (to))
            target->setValueNotifyingHost (target->getValue());
    }
};

PresetProcessor::PresetProcessor (const BusesProperties& buses, const juce::String& name, juce::AudioProcessorValueTreeState::ParameterLayout layout,
                                  const std::vector<Preset>& p, bool synth)
    : AudioProcessor (buses), state (*this, nullptr, juce::Identifier (name.removeCharacters (" ")), std::move (layout)), pluginName (name), presets (p), isSynth (synth)
{
}

PresetProcessor::~PresetProcessor()
{
    for (auto& a : aliases)
        state.removeParameterListener (a->from, a.get());
}

void PresetProcessor::alias (const juce::String& oldId, const juce::String& newId, std::function<float (float)> convert)
{
    jassert (state.getParameter (oldId) != nullptr && state.getParameter (newId) != nullptr);
    auto& a = aliases.emplace_back (std::make_unique<Alias> (*this, oldId, newId, std::move (convert)));
    state.addParameterListener (oldId, a.get());
}

bool PresetProcessor::isBusesLayoutSupported (const BusesLayout& layout) const
{
    const auto out = layout.getMainOutputChannelSet();

    if (out != juce::AudioChannelSet::stereo() && out != juce::AudioChannelSet::mono())
        return false;

    return isSynth || layout.getMainInputChannelSet() == out;
}

const juce::String PresetProcessor::getProgramName (int index)
{
    return juce::isPositiveAndBelow (index, getNumPrograms()) ? presets[static_cast<size_t> (index)].name : "";
}

void PresetProcessor::setCurrentProgram (int index)
{
    if (! juce::isPositiveAndBelow (index, getNumPrograms()))
        return;

    program = index;
    const auto& preset = presets[static_cast<size_t> (index)];

    for (auto* param : getParameters())
    {
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (param))
        {
            auto value = ranged->getDefaultValue();

            for (auto& [id, v] : preset.values)
                if (ranged->paramID == id)
                    value = ranged->convertTo0to1 (v);

            ranged->setValueNotifyingHost (value);
        }
    }
}

void PresetProcessor::getStateInformation (juce::MemoryBlock& data)
{
    auto tree = state.copyState();
    tree.setProperty ("program", program, nullptr);

    if (auto xml = tree.createXml())
        copyXmlToBinary (*xml, data);
}

void PresetProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto tree = juce::ValueTree::fromXml (*xml);

        if (tree.hasType (state.state.getType()))
        {
            program = tree.getProperty ("program", 0);

            // Saved before a parameter was replaced: the new one takes the old one's value. (Asked
            // before restoring, which adds what's missing to the tree.)
            std::vector<Alias*> older;

            for (auto& a : aliases)
                if (! tree.getChildWithProperty ("id", a->to).isValid())
                    older.push_back (a.get());

            {
                const juce::ScopedValueSetter<bool> quiet (restoring, true);
                state.replaceState (tree);
            }

            for (auto* a : older)
                if (auto* old = state.getRawParameterValue (a->from))
                    a->forward (old->load());
        }
    }
}

void PresetProcessor::writeScope (const juce::AudioBuffer<float>& buffer)
{
    if (buffer.getNumChannels() == 0)
        return;

    auto position = scopePosition.load (std::memory_order_relaxed);
    const auto* left = buffer.getReadPointer (0);
    const auto* right = buffer.getReadPointer (buffer.getNumChannels() > 1 ? 1 : 0);

    for (int i = 0; i < buffer.getNumSamples(); ++i, position = (position + 1) % scopeSize)
        scope[static_cast<size_t> (position)] = 0.5f * (left[i] + right[i]);

    scopePosition.store (position, std::memory_order_release);
}

void PresetProcessor::readScope (float* destination, int numSamples) const
{
    numSamples = std::min (numSamples, scopeSize);
    const auto end = scopePosition.load (std::memory_order_acquire);

    for (int i = 0; i < numSamples; ++i)
        destination[i] = scope[static_cast<size_t> ((end - numSamples + i + scopeSize) % scopeSize)];
}

void PresetProcessor::mergeKeyboard (juce::MidiBuffer& midi, int numSamples)
{
    keyboardState.processNextMidiBuffer (midi, 0, numSamples, true);
}

} // namespace gkp
