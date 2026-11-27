#include "PluginProcessor.h"
#include "PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout FruitJuiceProcessor::makeLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    auto flt = [&] (const char* id, const char* name, float lo, float hi, float def, float skew = 1.f)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id, 1 }, name,
                                                                 juce::NormalisableRange<float> (lo, hi, 0.f, skew), def));
    };
    auto onOff = [&] (const char* id, const char* name)
    {
        layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id, 1 }, name, false));
    };

    onOff ("sat_on", "Saturator On");
    flt ("sat_drive", "Drive", 0.f, 1.f, 0.45f);
    flt ("sat_tone", "Tone", 0.f, 1.f, 0.55f);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "sat_style", 1 }, "Saturation Style",
        juce::StringArray { "Tape", "Tube", "Digital", "Transformer", "Diode", "Fold", "Bitcrush" }, 0));
    flt ("sat_mix", "Saturator Mix", 0.f, 1.f, 1.f);

    onOff ("wid_on", "Widener On");
    flt ("wid_width", "Width", 0.f, 2.f, 1.f);
    flt ("wid_mix", "Widener Amount", 0.f, 1.f, 1.f);

    onOff ("del_on", "Delay On");
    flt ("del_time", "Delay Time", 0.f, 1.f, 0.4f);
    flt ("del_fb", "Delay Feedback", 0.f, 1.f, 0.35f);
    flt ("del_tone", "Delay Tone", 0.f, 1.f, 0.5f);
    flt ("del_mix", "Delay Mix", 0.f, 1.f, 0.3f);
    layout.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { "del_div", 1 }, "Delay Sync",
        juce::StringArray { "Free", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/8.", "1/4T", "1/4", "1/4.", "1/2", "1 bar" }, 8));

    onOff ("cho_on", "Chorus On");
    flt ("cho_rate", "Chorus Rate", 0.f, 1.f, 0.3f);
    flt ("cho_depth", "Chorus Depth", 0.f, 1.f, 0.5f);
    flt ("cho_mix", "Chorus Mix", 0.f, 1.f, 0.5f);

    onOff ("rev_on", "Reverb On");
    flt ("rev_size", "Reverb Size", 0.f, 1.f, 0.6f);
    flt ("rev_damp", "Reverb Damp", 0.f, 1.f, 0.5f);
    flt ("rev_pre", "Reverb Pre-delay", 0.f, 1.f, 0.2f);
    flt ("rev_mix", "Reverb Mix", 0.f, 1.f, 0.35f);

    onOff ("eq_on", "M/S EQ On");
    flt ("eq_mfreq", "Mid Freq", 40.f, 16000.f, 1000.f, 0.3f);
    flt ("eq_mq", "EQ Q", 0.3f, 8.f, 1.f, 0.5f);
    flt ("eq_sfreq", "Side Freq", 40.f, 16000.f, 4000.f, 0.3f);
    flt ("eq_mgain", "Mid Gain", -12.f, 12.f, 0.f);
    flt ("eq_sgain", "Side Gain", -12.f, 12.f, 0.f);

    onOff ("wob_on", "Wobble On");
    flt ("wob_rate", "Wobble Rate", 0.f, 1.f, 0.35f);
    flt ("wob_depth", "Wobble Depth", 0.f, 1.f, 0.45f);
    flt ("wob_drift", "Wobble Drift", 0.f, 1.f, 0.25f);
    flt ("wob_mix", "Wobble Mix", 0.f, 1.f, 0.5f);

    onOff ("pun_on", "Punch On");
    flt ("pun_attack", "Punch Attack", 0.f, 1.f, 0.5f);
    flt ("pun_sustain", "Punch Sustain", 0.f, 1.f, 0.5f);
    flt ("pun_impact", "Punch Impact", 0.f, 1.f, 0.3f);
    flt ("pun_mix", "Punch Amount", 0.f, 1.f, 1.f);
    return layout;
}

FruitJuiceProcessor::FruitJuiceProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", makeLayout())
{
}

void FruitJuiceProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    punch.prepare (sampleRate); sat.prepare (sampleRate); eq.prepare (sampleRate);
    wob.prepare (sampleRate); cho.prepare (sampleRate); del.prepare (sampleRate);
    rev.prepare (sampleRate, samplesPerBlock);
    widthSm.reset (sampleRate, 0.03);   widthSm.setCurrentAndTargetValue (1.f);
    widMixSm.reset (sampleRate, 0.03);  widMixSm.setCurrentAndTargetValue (1.f);
}

bool FruitJuiceProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto out = l.getMainOutputChannelSet();
    return (out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono())
           && out == l.getMainInputChannelSet();
}

void FruitJuiceProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c)
        buffer.clear (c, 0, buffer.getNumSamples());

    auto get = [this] (const char* id) { return apvts.getRawParameterValue (id)->load(); };

    bool playing = true;
    double bpm = 120.0;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) bpm = *b;
        }

    if (get ("pun_on") > 0.5f)
        punch.process (buffer, get ("pun_attack"), get ("pun_sustain"), get ("pun_impact"), get ("pun_mix"));

    if (get ("sat_on") > 0.5f)
        sat.process (buffer, get ("sat_drive"), get ("sat_tone"), (int) get ("sat_style"), get ("sat_mix"));

    if (get ("eq_on") > 0.5f)
        eq.process (buffer, get ("eq_mfreq"), get ("eq_mq"), get ("eq_sfreq"), get ("eq_mgain"), get ("eq_sgain"));

    if (get ("wob_on") > 0.5f)
        wob.process (buffer, get ("wob_rate"), get ("wob_depth"), get ("wob_drift"), get ("wob_mix"));

    if (get ("cho_on") > 0.5f)
        cho.process (buffer, get ("cho_rate"), get ("cho_depth"), get ("cho_mix"));

    if (get ("wid_on") > 0.5f && buffer.getNumChannels() >= 2)
    {
        widthSm.setTargetValue (get ("wid_width"));
        widMixSm.setTargetValue (get ("wid_mix"));
        auto* L = buffer.getWritePointer (0);
        auto* R = buffer.getWritePointer (1);
        for (int i = 0; i < buffer.getNumSamples(); ++i)
        {
            const float w = widthSm.getNextValue(), m = widMixSm.getNextValue();
            const float l = L[i], r = R[i];
            const float mid = 0.5f * (l + r), side = 0.5f * (l - r) * w;
            L[i] = l + ((mid + side) - l) * m;
            R[i] = r + ((mid - side) - r) * m;
        }
    }

    if (get ("del_on") > 0.5f)
    {
        static const float beats[] = { 0.f, 0.125f, 1.f / 6.f, 0.25f, 1.f / 3.f, 0.5f, 0.75f, 2.f / 3.f, 1.f, 1.5f, 2.f, 4.f };
        const int di = juce::jlimit (0, 11, (int) get ("del_div"));
        const float syncMs = beats[di] > 0.f ? (float) (beats[di] * 60000.0 / juce::jmax (20.0, bpm)) : 0.f;
        del.process (buffer, get ("del_time"), get ("del_fb") * 0.92f, get ("del_tone"), get ("del_mix"), playing, syncMs);
    }

    if (get ("rev_on") > 0.5f)
        rev.process (buffer, get ("rev_size"), get ("rev_damp"), get ("rev_pre"), get ("rev_mix"));
}

juce::AudioProcessorEditor* FruitJuiceProcessor::createEditor() { return new FruitJuiceEditor (*this); }

void FruitJuiceProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, dest);
}

void FruitJuiceProcessor::setStateInformation (const void* data, int size)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FruitJuiceProcessor(); }
