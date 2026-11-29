#pragma once

#include <array>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "plugin/PluginProcessor.h"

class NominalGainAudioProcessorEditor final : public juce::AudioProcessorEditor,
                                            private juce::Timer
{
public:
    explicit NominalGainAudioProcessorEditor (NominalGainAudioProcessor&);
    ~NominalGainAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool keyPressed (const juce::KeyPress& key) override;
    bool keyStateChanged (bool isKeyDown) override;

private:
    struct KeyMapping
    {
        int keyCode;
        int semitoneOffset;
    };

    void timerCallback() override;
    void configureComboBox (juce::ComboBox& box, const juce::StringArray& items);
    void configureSlider (juce::Slider& slider, juce::Label& label, const juce::String& text);
    void releaseAllTypedNotes();

    NominalGainAudioProcessor& audioProcessor;

    juce::ComboBox waveformBox;
    juce::ComboBox filterTypeBox;
    juce::Label waveformLabel;
    juce::Label filterTypeLabel;

    juce::TextButton referencePluckButton { "Reference Pluck" };
    juce::TextButton openSawButton { "Open Saw" };

    juce::Slider cutoffSlider;
    juce::Slider resonanceSlider;
    juce::Slider filterEnvAmountSlider;
    juce::Slider velocityToFilterSlider;

    juce::Slider filterAttackSlider;
    juce::Slider filterDecaySlider;
    juce::Slider filterSustainSlider;
    juce::Slider filterReleaseSlider;

    juce::Slider ampAttackSlider;
    juce::Slider ampDecaySlider;
    juce::Slider ampSustainSlider;
    juce::Slider ampReleaseSlider;
    juce::Slider outputGainSlider;

    juce::Label cutoffLabel;
    juce::Label resonanceLabel;
    juce::Label filterEnvAmountLabel;
    juce::Label velocityToFilterLabel;

    juce::Label filterAttackLabel;
    juce::Label filterDecayLabel;
    juce::Label filterSustainLabel;
    juce::Label filterReleaseLabel;

    juce::Label ampAttackLabel;
    juce::Label ampDecayLabel;
    juce::Label ampSustainLabel;
    juce::Label ampReleaseLabel;
    juce::Label outputGainLabel;

    juce::Label octaveBadge;

    juce::MidiKeyboardComponent keyboardComponent;

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> waveformAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> filterTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> cutoffAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> resonanceAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterEnvAmountAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> velocityToFilterAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterAttackAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterDecayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterSustainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterReleaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ampAttackAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ampDecayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ampSustainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ampReleaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputGainAttachment;

    static constexpr int kNumKeyMappings = 18;
    static constexpr std::array<KeyMapping, kNumKeyMappings> kKeyMappings { {
        { 'A', 0 },  { 'W', 1 },  { 'S', 2 },  { 'E', 3 },  { 'D', 4 },
        { 'F', 5 },  { 'T', 6 },  { 'G', 7 },  { 'Y', 8 },  { 'H', 9 },
        { 'U', 10 }, { 'J', 11 }, { 'K', 12 }, { 'O', 13 }, { 'L', 14 },
        { 'P', 15 }, { ';', 16 }, { '\'', 17 }
    } };

    std::array<int, kKeyMappings.size()> activeTypedNotes {};
    int baseOctaveMidi { 60 }; // C4

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NominalGainAudioProcessorEditor)
};
