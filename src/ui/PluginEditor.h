#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "plugin/PluginProcessor.h"

class NominalGainAudioProcessorEditor final : public juce::AudioProcessorEditor
{
public:
    explicit NominalGainAudioProcessorEditor (NominalGainAudioProcessor&);
    ~NominalGainAudioProcessorEditor() override = default;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    NominalGainAudioProcessor& audioProcessor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NominalGainAudioProcessorEditor)
};
