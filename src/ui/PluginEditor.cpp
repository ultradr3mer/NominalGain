#include "ui/PluginEditor.h"

NominalGainAudioProcessorEditor::NominalGainAudioProcessorEditor (NominalGainAudioProcessor& processor)
    : AudioProcessorEditor (&processor),
      audioProcessor (processor)
{
    juce::ignoreUnused (audioProcessor);
    setSize (720, 420);
}

void NominalGainAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();

    g.fillAll (juce::Colour (0xff181a1f));

    auto header = bounds.withHeight (52.0f);
    g.setColour (juce::Colour (0xff21242b));
    g.fillRect (header);

    g.setColour (juce::Colour (0xff4a9eff));
    g.fillRect (header.removeFromBottom (2.0f));

    g.setColour (juce::Colour (0xffe8ecf2));
    g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
    g.drawText ("NominalGain", 20, 0, 240, 50, juce::Justification::centredLeft);

    g.setColour (juce::Colour (0xff9aa3b2));
    g.setFont (juce::FontOptions (13.0f));
    g.drawText ("M0 Skeleton  |  VST3 / LV2 / Standalone",
                getWidth() - 300, 0, 280, 50, juce::Justification::centredRight);

    auto panel = getLocalBounds().reduced (24).withTrimmedTop (52);
    g.setColour (juce::Colour (0xff20232a));
    g.fillRoundedRectangle (panel.toFloat(), 8.0f);

    g.setColour (juce::Colour (0xff2f343f));
    g.drawRoundedRectangle (panel.toFloat(), 8.0f, 1.0f);

    g.setColour (juce::Colour (0xffc3cad6));
    g.setFont (juce::FontOptions (15.0f));
    g.drawText ("Synth engine ready for Milestone M1 (oscillator, filter, ADSR, keyboard).",
                panel.reduced (20), juce::Justification::centred);
}

void NominalGainAudioProcessorEditor::resized()
{
}
