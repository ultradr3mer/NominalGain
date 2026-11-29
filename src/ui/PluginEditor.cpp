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

NominalGainAudioProcessorEditor::NominalGainAudioProcessorEditor (NominalGainAudioProcessor& proc)
    : AudioProcessorEditor (&proc),
      audioProcessor (proc),
      keyboardComponent (proc.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    activeTypedNotes.fill (-1);

    auto& apvts = audioProcessor.getApvts();

    configureComboBox (waveformBox, { "Saw", "Square" });
    configureComboBox (filterTypeBox, { "Ladder 24dB", "SVF 12dB" });

    waveformLabel.setText ("Wave", juce::dontSendNotification);
    waveformLabel.setColour (juce::Label::textColourId, kTextSecondary);
    waveformLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (waveformLabel);

    filterTypeLabel.setText ("Filter", juce::dontSendNotification);
    filterTypeLabel.setColour (juce::Label::textColourId, kTextSecondary);
    filterTypeLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (filterTypeLabel);

    for (auto* btn : { &referencePluckButton, &openSawButton })
    {
        btn->setColour (juce::TextButton::buttonColourId, kPanelColour);
        btn->setColour (juce::TextButton::textColourOffId, kTextPrimary);
        btn->setWantsKeyboardFocus (false);
        addAndMakeVisible (*btn);
    }

    referencePluckButton.onClick = [this] { audioProcessor.applyPreset (0); };
    openSawButton.onClick = [this] { audioProcessor.applyPreset (1); };

    configureSlider (cutoffSlider, cutoffLabel, "Cutoff");
    configureSlider (resonanceSlider, resonanceLabel, "Resonance");
    configureSlider (filterEnvAmountSlider, filterEnvAmountLabel, "Env Amt");
    configureSlider (velocityToFilterSlider, velocityToFilterLabel, "Vel->Flt");

    configureSlider (filterAttackSlider, filterAttackLabel, "Attack");
    configureSlider (filterDecaySlider, filterDecayLabel, "Decay");
    configureSlider (filterSustainSlider, filterSustainLabel, "Sustain");
    configureSlider (filterReleaseSlider, filterReleaseLabel, "Release");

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
    filterEnvAmountAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "filterEnvAmount", filterEnvAmountSlider);
    velocityToFilterAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "velocityToFilter", velocityToFilterSlider);
    filterAttackAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "filterAttack", filterAttackSlider);
    filterDecayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "filterDecay", filterDecaySlider);
    filterSustainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "filterSustain", filterSustainSlider);
    filterReleaseAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "filterRelease", filterReleaseSlider);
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

    keyboardComponent.setAvailableRange (36, 96);
    keyboardComponent.setOctaveForMiddleC (4);
    keyboardComponent.setKeyWidth (24.0f);
    keyboardComponent.setWantsKeyboardFocus (false);
    addAndMakeVisible (keyboardComponent);

    setWantsKeyboardFocus (true);
    setSize (900, 470);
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
    slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 68, 20);
    slider.setColour (juce::Slider::backgroundColourId, kBgColour);
    slider.setColour (juce::Slider::trackColourId, kAccentColour);
    slider.setColour (juce::Slider::thumbColourId, kTextPrimary);
    slider.setColour (juce::Slider::textBoxTextColourId, kTextPrimary);
    slider.setColour (juce::Slider::textBoxOutlineColourId, kBorderColour);
    slider.setWantsKeyboardFocus (false);
    addAndMakeVisible (slider);

    label.setText (text, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, kTextSecondary);
    label.setFont (juce::FontOptions (12.0f));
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
    g.drawText ("NominalGain", 18, 0, 180, 46, juce::Justification::centredLeft);

    const auto content = getLocalBounds().withTrimmedTop (60).withTrimmedBottom (118).reduced (16, 4);
    const int gap = 12;
    const int colWidth = (content.getWidth() - 2 * gap) / 3;

    const auto col1 = content.withWidth (colWidth).toFloat();
    const auto col2 = content.withX (content.getX() + colWidth + gap).withWidth (colWidth).toFloat();
    const auto col3 = content.withX (content.getX() + 2 * (colWidth + gap)).withWidth (colWidth).toFloat();

    for (const auto& panel : { col1, col2, col3 })
    {
        g.setColour (kPanelColour);
        g.fillRoundedRectangle (panel, 8.0f);
        g.setColour (kBorderColour);
        g.drawRoundedRectangle (panel, 8.0f, 1.0f);
    }

    g.setColour (kTextPrimary);
    g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
    g.drawText ("OSCILLATOR & FILTER", col1.reduced (12, 10).removeFromTop (18), juce::Justification::centredLeft);
    g.drawText ("FILTER ENVELOPE", col2.reduced (12, 10).removeFromTop (18), juce::Justification::centredLeft);
    g.drawText ("AMP ENVELOPE & OUTPUT", col3.reduced (12, 10).removeFromTop (18), juce::Justification::centredLeft);
}

void NominalGainAudioProcessorEditor::resized()
{
    referencePluckButton.setBounds (190, 10, 130, 26);
    openSawButton.setBounds (328, 10, 96, 26);
    octaveBadge.setBounds (getWidth() - 240, 10, 222, 26);

    auto area = getLocalBounds();
    auto keyboardArea = area.removeFromBottom (104).reduced (16, 8);
    keyboardComponent.setBounds (keyboardArea);

    auto content = area.withTrimmedTop (60).withTrimmedBottom (8).reduced (16, 4);
    const int gap = 12;
    const int colWidth = (content.getWidth() - 2 * gap) / 3;

    auto col1 = content.withWidth (colWidth).reduced (12, 10);
    auto col2 = content.withX (content.getX() + colWidth + gap).withWidth (colWidth).reduced (12, 10);
    auto col3 = content.withX (content.getX() + 2 * (colWidth + gap)).withWidth (colWidth).reduced (12, 10);

    col1.removeFromTop (24);
    col2.removeFromTop (24);
    col3.removeFromTop (24);

    auto placeRow = [] (juce::Rectangle<int>& col, juce::Label& lbl, juce::Component& comp)
    {
        auto row = col.removeFromTop (28);
        lbl.setBounds (row.removeFromLeft (66));
        comp.setBounds (row);
        col.removeFromTop (8);
    };

    auto comboRow = col1.removeFromTop (26);
    const int half = (comboRow.getWidth() - 8) / 2;
    auto wavePart = comboRow.withWidth (half);
    waveformLabel.setBounds (wavePart.removeFromLeft (40));
    waveformBox.setBounds (wavePart);

    auto filterPart = comboRow.withLeft (comboRow.getX() + half + 8);
    filterTypeLabel.setBounds (filterPart.removeFromLeft (38));
    filterTypeBox.setBounds (filterPart);
    col1.removeFromTop (10);

    placeRow (col1, cutoffLabel, cutoffSlider);
    placeRow (col1, resonanceLabel, resonanceSlider);
    placeRow (col1, filterEnvAmountLabel, filterEnvAmountSlider);
    placeRow (col1, velocityToFilterLabel, velocityToFilterSlider);

    placeRow (col2, filterAttackLabel, filterAttackSlider);
    placeRow (col2, filterDecayLabel, filterDecaySlider);
    placeRow (col2, filterSustainLabel, filterSustainSlider);
    placeRow (col2, filterReleaseLabel, filterReleaseSlider);

    placeRow (col3, ampAttackLabel, ampAttackSlider);
    placeRow (col3, ampDecayLabel, ampDecaySlider);
    placeRow (col3, ampSustainLabel, ampSustainSlider);
    placeRow (col3, ampReleaseLabel, ampReleaseSlider);
    placeRow (col3, outputGainLabel, outputGainSlider);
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
