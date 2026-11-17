#include "Effects.h"

#include "Parameters.h"

namespace pms
{

Effects::Effects (juce::AudioProcessorValueTreeState& state) : body (state)
{
    pan           = state.getRawParameterValue (ids::pan);
    chorusRate    = state.getRawParameterValue (ids::chorusRate);
    chorusDepth   = state.getRawParameterValue (ids::chorusDepth);
    chorusMix     = state.getRawParameterValue (ids::chorusMix);
    delayTime     = state.getRawParameterValue (ids::delayTime);
    delayFeedback = state.getRawParameterValue (ids::delayFeedback);
    delayMix      = state.getRawParameterValue (ids::delayMix);
    reverbSize    = state.getRawParameterValue (ids::reverbSize);
    reverbDamping = state.getRawParameterValue (ids::reverbDamping);
    reverbMix     = state.getRawParameterValue (ids::reverbMix);
}

void Effects::prepare (double newSampleRate, int maxBlockSize)
{
    sampleRate = newSampleRate;
    stereo.setSize (2, juce::jmax (1, maxBlockSize));

    const juce::dsp::ProcessSpec spec { sampleRate, (juce::uint32) juce::jmax (1, maxBlockSize), 2 };

    chorus.prepare (spec);
    chorus.setCentreDelay (12.0f);
    chorus.setFeedback (0.0f);

    delay.setMaximumDelayInSamples ((int) (maxDelaySeconds * sampleRate) + 4);
    delay.prepare (spec);

    reverb.prepare (spec);
    body.prepare (sampleRate, maxBlockSize);

    delaySamples.reset (sampleRate, 0.15);
    delaySamples.setCurrentAndTargetValue (delayTime->load() * (float) sampleRate);
    delayWet.reset (sampleRate, 0.03);
    delayWet.setCurrentAndTargetValue (delayMix->load());
    panLeft.reset (sampleRate, 0.03);
    panRight.reset (sampleRate, 0.03);
    panLeft.setCurrentAndTargetValue (juce::jmin (1.0f, 1.0f - pan->load()));
    panRight.setCurrentAndTargetValue (juce::jmin (1.0f, 1.0f + pan->load()));

    chorusActive = delayActive = reverbActive = false;
}

void Effects::process (juce::AudioBuffer<float>& buffer)
{
    const int numSamples = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    if (numSamples == 0 || numChannels == 0)
        return;

    // Hosts duerfen groessere Bloecke schicken als angekuendigt - dann ausnahmsweise wachsen
    if (stereo.getNumSamples() < numSamples)
        stereo.setSize (2, numSamples, false, false, true);

    for (int ch = 0; ch < 2; ++ch)
        stereo.copyFrom (ch, 0, buffer, juce::jmin (ch, numChannels - 1), 0, numSamples);

    auto block = juce::dsp::AudioBlock<float> (stereo).getSubBlock (0, (size_t) numSamples);

    body.process (block);
    processChorus (block);
    processDelay (block);
    processReverb (block);
    processPan (block);

    if (numChannels >= 2)
    {
        buffer.copyFrom (0, 0, stereo, 0, 0, numSamples);
        buffer.copyFrom (1, 0, stereo, 1, 0, numSamples);
    }
    else
    {
        buffer.clear (0, 0, numSamples);
        buffer.addFrom (0, 0, stereo, 0, 0, numSamples, 0.5f);
        buffer.addFrom (0, 0, stereo, 1, 0, numSamples, 0.5f);
    }
}

//==============================================================================
void Effects::processChorus (juce::dsp::AudioBlock<float>& block)
{
    const auto mix = chorusMix->load();

    if (mix <= 0.0005f)
    {
        if (chorusActive)
            chorus.reset();

        chorusActive = false;
        return;
    }

    chorusActive = true;
    chorus.setRate (chorusRate->load());
    chorus.setDepth (chorusDepth->load());
    chorus.setMix (mix);
    chorus.process (juce::dsp::ProcessContextReplacing<float> (block));
}

void Effects::processDelay (juce::dsp::AudioBlock<float>& block)
{
    const auto mix = delayMix->load();
    delayWet.setTargetValue (mix);

    if (mix <= 0.0005f && ! delayWet.isSmoothing())
    {
        if (delayActive)
        {
            delay.reset();
            delayDamping[0] = delayDamping[1] = 0.0f;
        }

        delayActive = false;
        delaySamples.setCurrentAndTargetValue (delayTime->load() * (float) sampleRate);
        return;
    }

    delayActive = true;
    delaySamples.setTargetValue (juce::jlimit (1.0f, maxDelaySeconds * (float) sampleRate, delayTime->load() * (float) sampleRate));

    const auto feedback = juce::jlimit (0.0f, 0.95f, delayFeedback->load());
    auto* left = block.getChannelPointer (0);
    auto* right = block.getChannelPointer (1);

    for (size_t i = 0; i < block.getNumSamples(); ++i)
    {
        const auto time = delaySamples.getNextValue();
        const auto wet = delayWet.getNextValue();
        float* samples[2] = { left + i, right + i };

        for (int ch = 0; ch < 2; ++ch)
        {
            const auto echo = delay.popSample (ch, time);
            delayDamping[ch] += 0.45f * (echo - delayDamping[ch]);
            delay.pushSample (ch, *samples[ch] + delayDamping[ch] * feedback);
            *samples[ch] += echo * wet;
        }
    }
}

void Effects::processReverb (juce::dsp::AudioBlock<float>& block)
{
    const auto mix = reverbMix->load();

    if (mix <= 0.0005f)
    {
        if (reverbActive)
            reverb.reset();

        reverbActive = false;
        return;
    }

    reverbActive = true;

    // juce::Reverb verstaerkt intern: dryLevel 0.5 entspricht dem unveraenderten Signal
    juce::dsp::Reverb::Parameters p;
    p.roomSize = reverbSize->load();
    p.damping = reverbDamping->load();
    p.wetLevel = 0.4f * mix;
    p.dryLevel = 0.5f * (1.0f - 0.5f * mix);
    p.width = 1.0f;
    p.freezeMode = 0.0f;
    reverb.setParameters (p);
    reverb.process (juce::dsp::ProcessContextReplacing<float> (block));
}

void Effects::processPan (juce::dsp::AudioBlock<float>& block)
{
    // Balance-Regler: in der Mitte bleiben beide Kanaele unveraendert
    const auto position = juce::jlimit (-1.0f, 1.0f, pan->load());
    panLeft.setTargetValue (juce::jmin (1.0f, 1.0f - position));
    panRight.setTargetValue (juce::jmin (1.0f, 1.0f + position));

    auto* left = block.getChannelPointer (0);
    auto* right = block.getChannelPointer (1);

    for (size_t i = 0; i < block.getNumSamples(); ++i)
    {
        left[i] *= panLeft.getNextValue();
        right[i] *= panRight.getNextValue();
    }
}

} // namespace pms
