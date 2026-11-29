#include "ui/PluginEditor.h"
#include <cctype>

namespace
{
const juce::Colour kBgColour       { 0xff181a1f };
const juce::Colour kHeaderColour   { 0xff21242b };
const juce::Colour kPanelColour    { 0xff20232a };
const juce::Colour kBorderColour   { 0xff2f343f };
const juce::Colour kAccentColour   { 0xff4a9eff };
const juce::Colour kTextPrimary    { 0xffe8ecf2 };
const juce::Colour kTextSecondary  { 0xff9aa3b2 };
} // namespace

NominalGainAudioProcessorEditor::NominalGainAudioProcessorEditor (NominalGainAudioProcessor& processor)
    : AudioProcessorEditor (&processor),
      audioProcessor (processor),
      keyboardComponent (processor.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    activeTypedNotes.fill (-1);

    auto& apvts = audioProcessor.getApvts();

    configureComboBox (waveformBox, { "Saw", "Square" });
    configureComboBox (filterTypeBox, { "Ladder 24dB", "SVF 12dB" });

    waveformLabel.setText ("Waveform", juce::dontSendNotification);
    waveformLabel.setColour (juce::Label::textColourId, kTextSecondary);
    waveformLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (waveformLabel);

    filterTypeLabel.setText ("Filter", juce::dontSendNotification);
    filterTypeLabel.setColour (juce::Label::textColourId, kTextSecondary);
    filterTypeLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (filterTypeLabel);

    configureSlider (cutoffSlider, cutoffLabel, "Cutoff");
    configureSlider (resonanceSlider, resonanceLabel, "Resonance");
    configureSlider (ampAttackSlider, ampAttackLabel, "Attack");
    configureSlider (ampDecaySlider, ampDecayLabel, "Decay");
    configureSlider (ampSustainSlider, ampSustainLabel, "Sustain");
    configureSlider (ampReleaseSlider, ampReleaseLabel, "Release");
    configureSlider (outputGainSlider, outputGainLabel, "Gain");

    waveformAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "waveform", waveformBox);
    filterTypeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "filterType", filterTypeBox);
    cutoffAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "cutoff", cutoffSlider);
    resonanceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "resonance", resonanceSlider);
    ampAttackAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "ampAttack", ampAttackSlider);
    ampDecayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "ampDecay", ampDecaySlider);
    ampSustainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "ampSustain", ampSustainSlider);
    ampReleaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "ampRelease", ampReleaseSlider);
    outputGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "outputGain", outputGainSlider);

    octaveBadge.setColour (juce::Label::textColourId, kTextSecondary);
    octaveBadge.setFont (juce::FontOptions (12.0f));
    octaveBadge.setJustificationType (juce::Justification::centredRight);
    octaveBadge.setText ("Keys: A-K (Z/X Oct C4)", juce::dontSendNotification);
    addAndMakeVisible (octaveBadge);

    keyboardComponent.setAvailableRange (36, 96); // C2 .. C7
    keyboardComponent.setOctaveForMiddleC (4);
    keyboardComponent.setKeyWidth (24.0f);
    keyboardComponent.setWantsKeyboardFocus (false);
    addAndMakeVisible (keyboardComponent);

    setWantsKeyboardFocus (true);
    setSize (780, 440);
    startTimerHz (15);
}

NominalGainAudioProcessorEditor::~NominalGainAudioProcessorEditor()
{
    stopTimer();
    releaseAllTypedNotes();
}

void NominalGainAudioProcessorEditor::configureComboBox (juce::ComboBox& box, const juce::StringArray& items)
{
    for (int i = 0; i < items.size(); ++i)
        box.addItem (items[i], i + 1);

    box.setColour (juce::ComboBox::backgroundColourId, kBgColour);
    box.setColour (juce::ComboBox::textColourId, kTextPrimary);
    box.setColour (juce::ComboBox::outlineColourId, kBorderColour);
    box.setWantsKeyboardFocus (false);
    addAndMakeVisible (box);
}

void NominalGainAudioProcessorEditor::configureSlider (juce::Slider& slider, juce::Label& label, const juce::String& text)
{
    slider.setSliderStyle (juce::Slider::LinearHorizontal);
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 72, 22);
    slider.setColour (juce::Slider::backgroundColourId, kBgColour);
    slider.setColour (juce::Slider::trackColourId, kAccentColour);
    slider.setColour (juce::Slider::thumbColourId, kTextPrimary);
    slider.setColour (juce::Slider::textBoxTextColourId, kTextPrimary);
    slider.setColour (juce::Slider::textBoxOutlineColourId, kBorderColour);
    slider.setWantsKeyboardFocus (false);
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, kTextSecondary);
    label.setFont (juce::FontOptions (12.5f));
    addAndMakeVisible (label);
}

void NominalGainAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (kBgColour);

    auto header = getLocalBounds().removeFromTop (48).toFloat();
    g.setColour (kHeaderColour);
    g.fillRect (header);

    g.setColour (kAccentColour);
    g.fillRect (header.removeFromBottom (2.0f));

    g.setColour (kTextPrimary);
    g.setFont (juce::FontOptions (19.0f, juce::Font::bold));
    g.drawText ("NominalGain", 18, 0, 220, 46, juce::Justification::centredLeft);

    const auto content = getLocalBounds().withTrimmedTop (60).withTrimmedBottom (118).reduced (16, 4);
    const int halfWidth = (content.getWidth() - 12) / 2;

    const auto leftPanel = content.withWidth (halfWidth).toFloat();
    const auto rightPanel = content.withLeft (content.getX() + halfWidth + 12).toFloat();

    for (const auto& panel : { leftPanel, rightPanel })
    {
        g.setColour (kPanelColour);
        g.fillRoundedRectangle (panel, 8.0f);
        g.setColour (kBorderColour);
        g.drawRoundedRectangle (panel, 8.0f, 1.0f);
    }

    g.setColour (kTextPrimary);
    g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
    g.drawText ("OSCILLATOR & FILTER", leftPanel.reduced (14, 10).removeFromTop (20), juce::Justification::centredLeft);
    g.drawText ("AMP ENVELOPE & OUTPUT", rightPanel.reduced (14, 10).removeFromTop (20), juce::Justification::centredLeft);
}

void NominalGainAudioProcessorEditor::resized()
{
    octaveBadge.setBounds (getWidth() - 260, 10, 242, 28);

    auto area = getLocalBounds();
    auto keyboardArea = area.removeFromBottom (104).reduced (16, 8);
    keyboardComponent.setBounds (keyboardArea);

    auto content = area.withTrimmedTop (60).withTrimmedBottom (8).reduced (16, 4);
    const int halfWidth = (content.getWidth() - 12) / 2;

    auto left = content.withWidth (halfWidth).reduced (14, 12);
    auto right = content.withLeft (content.getX() + halfWidth + 12).reduced (14, 12);

    left.removeFromTop (26);
    right.removeFromTop (26);

    auto placeRow = [] (juce::Rectangle<int>& col, juce::Label& lbl, juce::Component& comp)
    {
        auto row = col.removeFromTop (30);
        lbl.setBounds (row.removeFromLeft (78));
        comp.setBounds (row);
        col.removeFromTop (8);
    };

    auto comboRow = left.removeFromTop (30);
    const int colHalf = (comboRow.getWidth() - 10) / 2;
    auto wavePart = comboRow.withWidth (colHalf);
    waveformLabel.setBounds (wavePart.removeFromLeft (64));
    waveformBox.setBounds (wavePart);

    auto filterPart = comboRow.withLeft (comboRow.getX() + colHalf + 10);
    filterTypeLabel.setBounds (filterPart.removeFromLeft (44));
    filterTypeBox.setBounds (filterPart);
    left.removeFromTop (12);

    placeRow (left, cutoffLabel, cutoffSlider);
    placeRow (left, resonanceLabel, resonanceSlider);
    placeRow (left, outputGainLabel, outputGainSlider);

    placeRow (right, ampAttackLabel, ampAttackSlider);
    placeRow (right, ampDecayLabel, ampDecaySlider);
    placeRow (right, ampSustainLabel, ampSustainSlider);
    placeRow (right, ampReleaseLabel, ampReleaseSlider);
}

bool NominalGainAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    const int code = std::toupper (key.getKeyCode());

    if (code == 'Z')
    {
        releaseAllTypedNotes();
        baseOctaveMidi = std::max (24, baseOctaveMidi - 12);
        octaveBadge.setText ("Keys: A-K (Z/X Oct C" + juce::String (baseOctaveMidi / 12 - 1) + ")",
                             juce::dontSendNotification);
        return true;
    }

    if (code == 'X')
    {
        releaseAllTypedNotes();
        baseOctaveMidi = std::min (84, baseOctaveMidi + 12);
        octaveBadge.setText ("Keys: A-K (Z/X Oct C" + juce::String (baseOctaveMidi / 12 - 1) + ")",
                             juce::dontSendNotification);
        return true;
    }

    for (size_t i = 0; i < kKeyMappings.size(); ++i)
    {
        const int mappedCode = std::toupper (kKeyMappings[i].keyCode);
        if (code == mappedCode)
        {
            if (activeTypedNotes[i] < 0)
            {
                const int note = juce::jlimit (0, 127, baseOctaveMidi + kKeyMappings[i].semitoneOffset);
                activeTypedNotes[i] = note;
                audioProcessor.getKeyboardState().noteOn (1, note, 0.85f);
            }
            return true;
        }
    }

    return false;
}

bool NominalGainAudioProcessorEditor::keyStateChanged (bool /*isKeyDown*/)
{
    bool handled = false;
    for (size_t i = 0; i < kKeyMappings.size(); ++i)
    {
        if (activeTypedNotes[i] >= 0)
        {
            const int mapped = kKeyMappings[i].keyCode;
            if (! juce::KeyPress::isKeyCurrentlyDown (mapped)
                && ! juce::KeyPress::isKeyCurrentlyDown (std::tolower (mapped)))
            {
                audioProcessor.getKeyboardState().noteOff (1, activeTypedNotes[i], 0.0f);
                activeTypedNotes[i] = -1;
                handled = true;
            }
        }
    }
    return handled;
}

void NominalGainAudioProcessorEditor::timerCallback()
{
    if (! hasKeyboardFocus (true))
    {
        // Only grab focus automatically if the plugin window itself is active.
        if (auto* peer = getPeer(); peer != nullptr && peer->isFocused())
            grabKeyboardFocus();
    }
}

void NominalGainAudioProcessorEditor::releaseAllTypedNotes()
{
    for (size_t i = 0; i < activeTypedNotes.size(); ++i)
    {
        if (activeTypedNotes[i] >= 0)
        {
            audioProcessor.getKeyboardState().noteOff (1, activeTypedNotes[i], 0.0f);
            activeTypedNotes[i] = -1;
        }
    }
}
