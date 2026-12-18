#include "ui/PluginEditor.h"
#include "plugin/OfflineWavRenderer.h"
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

using nominalgain::plugin::PresetFile;

NominalGainAudioProcessorEditor::NominalGainAudioProcessorEditor (NominalGainAudioProcessor& proc)
    : AudioProcessorEditor (&proc),
      audioProcessor (proc),
      keyboardComponent (proc.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    auto& apvts = audioProcessor.getApvts();

    configureComboBox (waveformBox, { "Saw", "Square" });
    configureComboBox (filterTypeBox, { "Ladder 24dB", "SVF 12dB" });

    waveformLabel.setText ("Wave", juce::dontSendNotification);
    waveformLabel.setColour (juce::Label::textColourId, kTextSecondary);
    waveformLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (waveformLabel);

    filterTypeLabel.setText ("Type", juce::dontSendNotification);
    filterTypeLabel.setColour (juce::Label::textColourId, kTextSecondary);
    filterTypeLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (filterTypeLabel);

    configureComboBox (presetBox, {});
    presetBox.setTooltip ("Factory presets, then your saved presets (" + PresetFile::getDefaultDirectory().getFullPathName() + ")");
    presetBox.onChange = [this] { applySelectedPreset(); };
    savePresetButton.setColour (juce::TextButton::buttonColourId, kPanelColour);
    savePresetButton.setColour (juce::TextButton::textColourOffId, kTextPrimary);
    savePresetButton.setWantsKeyboardFocus (false);
    savePresetButton.setTooltip ("Save the current sound as a user preset");
    savePresetButton.onClick = [this] { launchSavePresetDialog(); };
    addAndMakeVisible (savePresetButton);
    rebuildPresetMenu (audioProcessor.getCurrentProgram() + 1);

    // View toggle: Synth | Piano Roll
    for (auto* btn : { &synthViewButton, &pianoRollViewButton })
    {
        btn->setClickingTogglesState (true);
        btn->setRadioGroupId (0x4e47);
        btn->setColour (juce::TextButton::buttonColourId, kPanelColour);
        btn->setColour (juce::TextButton::buttonOnColourId, kAccentColour);
        btn->setColour (juce::TextButton::textColourOffId, kTextSecondary);
        btn->setColour (juce::TextButton::textColourOnId, kTextPrimary);
        btn->setWantsKeyboardFocus (false);
        addAndMakeVisible (*btn);
    }
    synthViewButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    pianoRollViewButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    synthViewButton.setToggleState (true, juce::dontSendNotification);
    synthViewButton.onClick = [this] { if (synthViewButton.getToggleState()) setPianoRollVisible (false); };
    pianoRollViewButton.onClick = [this] { if (pianoRollViewButton.getToggleState()) setPianoRollVisible (true); };

    pianoRoll = std::make_unique<PianoRollComponent> (proc);
    pianoRoll->onStatusMessage = [this] (const juce::String& msg)
    {
        midiFileLabel.setText (msg, juce::dontSendNotification);
    };
    addChildComponent (*pianoRoll);


    configureSlider (cutoffSlider, cutoffLabel, "Cutoff");
    configureSlider (resonanceSlider, resonanceLabel, "Resonance");
    configureSlider (filterEnvAmountSlider, filterEnvAmountLabel, "Env Amt");
    configureSlider (velocityToFilterSlider, velocityToFilterLabel, "Vel->Flt");
    configureSlider (driveSlider, driveLabel, "Drive");

    configureSlider (filterAttackSlider, filterAttackLabel, "Attack");
    configureSlider (filterDecaySlider, filterDecayLabel, "Decay");
    configureSlider (filterSustainSlider, filterSustainLabel, "Sustain");
    configureSlider (filterReleaseSlider, filterReleaseLabel, "Release");

    configureSlider (ampAttackSlider, ampAttackLabel, "Attack");
    configureSlider (ampDecaySlider, ampDecayLabel, "Decay");
    configureSlider (ampSustainSlider, ampSustainLabel, "Sustain");
    configureSlider (ampReleaseSlider, ampReleaseLabel, "Release");
    configureSlider (outputGainSlider, outputGainLabel, "Gain");

    configureSlider (reverbMixSlider, reverbMixLabel, "Mix");
    configureSlider (reverbSizeSlider, reverbSizeLabel, "Size");
    configureSlider (reverbLowCutSlider, reverbLowCutLabel, "Low Cut");
    configureLabel (reverbEnabledLabel, "Reverb");

    configureSlider (unisonVoicesSlider, unisonVoicesLabel, "Voices");
    configureSlider (unisonDetuneSlider, unisonDetuneLabel, "Detune");
    configureSlider (stereoSpreadSlider, stereoSpreadLabel, "Spread");
    configureSlider (midLayerSlider, midLayerLabel, "Mid Layer");
    midLayerSlider.setTooltip ("Square one octave up, for upper-mid bite");

    configureSlider (pitchEnvAmountSlider, pitchEnvAmountLabel, "Pitch Env");
    configureSlider (pitchEnvDecaySlider, pitchEnvDecayLabel, "Pitch Dec");
    configureSlider (lfoRateSlider, lfoRateLabel, "LFO Rate");
    configureSlider (lfoToPitchSlider, lfoToPitchLabel, "LFO Pitch");
    configureSlider (lfoToFilterSlider, lfoToFilterLabel, "LFO Filter");
    pitchEnvAmountSlider.setTooltip ("Semitones above the note at note-on, dropping onto it (plucked-string attack)");
    pitchEnvDecaySlider.setTooltip ("Pitch envelope decay time constant (ms)");
    lfoRateSlider.setTooltip ("Sine LFO rate (Hz), free-running, shared by all voices");
    lfoToPitchSlider.setTooltip ("LFO -> oscillator pitch wobble (cents)");
    lfoToFilterSlider.setTooltip ("LFO -> filter cutoff wobble (octaves)");

    configureLabel (delayEnabledLabel, "Delay");
    configureLabel (delayDivisionLabel, "Time");
    configureComboBox (delayDivisionBox, { "1/8", "3/16 (dotted 1/8)", "1/4" });
    configureSlider (delayFeedbackSlider, delayFeedbackLabel, "Feedback");
    configureSlider (delayMixSlider, delayMixLabel, "Mix");

    configureLabel (sidechainEnabledLabel, "Duck 4/4");
    configureSlider (sidechainDepthSlider, sidechainDepthLabel, "Depth");

    configureLabel (tempoSourceLabel, "Source");
    configureComboBox (tempoSourceBox, { "Auto", "Manual" });
    tempoSourceBox.setTooltip ("Auto: host tempo, else the Piano Roll pattern's BPM, else the manual BPM");
    configureSlider (tempoSlider, tempoLabel, "BPM");
    tempoStatusLabel.setColour (juce::Label::textColourId, kTextSecondary);
    tempoStatusLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (tempoStatusLabel);

    for (auto* toggle : { &reverbEnabledButton, &delayEnabledButton, &sidechainEnabledButton, &loopButton })
    {
        toggle->setColour (juce::ToggleButton::textColourId, kTextPrimary);
        toggle->setColour (juce::ToggleButton::tickColourId, kAccentColour);
        toggle->setColour (juce::ToggleButton::tickDisabledColourId, kTextSecondary);
        toggle->setWantsKeyboardFocus (false);
        addAndMakeVisible (*toggle);
    }

    // MIDI file player bar (free-running: own Play/Stop, tempo from the file).
    auto& player = audioProcessor.getMidiFilePlayer();

    for (auto* btn : { &loadMidiButton, &playStopButton, &renderWavButton })
    {
        btn->setColour (juce::TextButton::buttonColourId, kBgColour);
        btn->setColour (juce::TextButton::textColourOffId, kTextPrimary);
        btn->setWantsKeyboardFocus (false);
        addAndMakeVisible (*btn);
    }

    loadMidiButton.onClick = [this] { launchMidiFileChooser(); };
    playStopButton.onClick = [this]
    {
        auto& p = audioProcessor.getMidiFilePlayer();
        if (p.isPlaying())
            p.stop();
        else
            p.play();
        updatePlayerControls();
    };
    renderWavButton.onClick = [this] { launchWavRenderChooser(); };

    loopButton.setToggleState (player.isLooping(), juce::dontSendNotification);
    loopButton.onClick = [this] { audioProcessor.getMidiFilePlayer().setLooping (loopButton.getToggleState()); };

    midiFileLabel.setColour (juce::Label::textColourId, kTextPrimary);
    midiFileLabel.setFont (juce::FontOptions (12.5f));
    midiFileLabel.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (midiFileLabel);

    midiTimeLabel.setColour (juce::Label::textColourId, kTextSecondary);
    midiTimeLabel.setFont (juce::FontOptions (12.5f));
    midiTimeLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (midiTimeLabel);

    if (player.hasLoadedSequence())
        midiFileLabel.setText (player.getLoadedFileName(), juce::dontSendNotification);
    else
        midiFileLabel.setText ("No MIDI file loaded", juce::dontSendNotification);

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
    driveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "drive", driveSlider);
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
    reverbEnabledAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "reverbEnabled", reverbEnabledButton);
    reverbMixAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "reverbMix", reverbMixSlider);
    reverbSizeAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "reverbSize", reverbSizeSlider);
    reverbLowCutAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "reverbLowCut", reverbLowCutSlider);
    unisonVoicesAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "unisonVoices", unisonVoicesSlider);
    unisonDetuneAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "unisonDetune", unisonDetuneSlider);
    stereoSpreadAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "stereoSpread", stereoSpreadSlider);
    midLayerAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "midLayerMix", midLayerSlider);
    pitchEnvAmountAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "pitchEnvAmount", pitchEnvAmountSlider);
    pitchEnvDecayAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "pitchEnvDecay", pitchEnvDecaySlider);
    lfoRateAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "lfoRate", lfoRateSlider);
    lfoToPitchAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "lfoToPitch", lfoToPitchSlider);
    lfoToFilterAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "lfoToFilter", lfoToFilterSlider);
    delayEnabledAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "delayEnabled", delayEnabledButton);
    delayDivisionAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "delayDivision", delayDivisionBox);
    delayFeedbackAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "delayFeedback", delayFeedbackSlider);
    delayMixAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "delayMix", delayMixSlider);
    sidechainEnabledAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (
        apvts, "sidechainEnabled", sidechainEnabledButton);
    sidechainDepthAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "sidechainDepth", sidechainDepthSlider);
    tempoSourceAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (
        apvts, "tempoSource", tempoSourceBox);
    tempoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
        apvts, "tempo", tempoSlider);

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

    keyboardComponent.isChordMode = [this] { return chordMode != nominalgain::plugin::ChordType::single; };
    keyboardComponent.onChordDown = [this] (int root) { startHeldChord (mouseChord, nominalgain::plugin::makeChord (root, chordMode)); };
    keyboardComponent.onChordUp = [this] { stopHeldChord (mouseChord); };

    // Chord bar: Note | Major | Minor for clicks and musical typing, plus the progression pads.
    for (auto* lbl : { &chordModeLabel, &progressionLabel })
    {
        lbl->setColour (juce::Label::textColourId, kTextSecondary);
        lbl->setFont (juce::FontOptions (12.0f, juce::Font::bold));
        addAndMakeVisible (*lbl);
    }
    chordModeLabel.setText ("CHORDS", juce::dontSendNotification);
    progressionLabel.setText ("PROGRESSION (keys 1-4)", juce::dontSendNotification);
    progressionLabel.setJustificationType (juce::Justification::centredRight);

    for (auto* btn : { &chordNoteButton, &chordMajorButton, &chordMinorButton })
    {
        btn->setClickingTogglesState (true);
        btn->setRadioGroupId (0x4348);
        btn->setColour (juce::TextButton::buttonColourId, kBgColour);
        btn->setColour (juce::TextButton::buttonOnColourId, kAccentColour);
        btn->setColour (juce::TextButton::textColourOffId, kTextSecondary);
        btn->setColour (juce::TextButton::textColourOnId, kTextPrimary);
        btn->setWantsKeyboardFocus (false);
        addAndMakeVisible (*btn);
    }
    chordNoteButton.setConnectedEdges (juce::Button::ConnectedOnRight);
    chordMajorButton.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    chordMinorButton.setConnectedEdges (juce::Button::ConnectedOnLeft);
    chordNoteButton.setToggleState (true, juce::dontSendNotification);
    chordNoteButton.onClick = [this] { if (chordNoteButton.getToggleState()) setChordMode (nominalgain::plugin::ChordType::single); };
    chordMajorButton.onClick = [this] { if (chordMajorButton.getToggleState()) setChordMode (nominalgain::plugin::ChordType::major); };
    chordMinorButton.onClick = [this] { if (chordMinorButton.getToggleState()) setChordMode (nominalgain::plugin::ChordType::minor); };

    for (size_t i = 0; i < padButtons.size(); ++i)
    {
        auto& pad = padButtons[i];
        pad.setButtonText (juce::String (nominalgain::plugin::kProgressionPads[i].name).replace ("b", juce::String::fromUTF8 ("\xe2\x99\xad")));
        pad.setColour (juce::TextButton::buttonColourId, kPanelColour);
        pad.setColour (juce::TextButton::buttonOnColourId, kAccentColour);
        pad.setColour (juce::TextButton::textColourOffId, kTextPrimary);
        pad.setColour (juce::TextButton::textColourOnId, kTextPrimary);
        pad.setWantsKeyboardFocus (false);
        pad.setTooltip ("Hold to play (key " + juce::String ((int) i + 1) + ")");
        // Press-and-hold: sound while the mouse button is down.
        pad.onStateChange = [this, i]
        {
            const bool down = padButtons[i].isDown();
            if (down != padHeldByMouse[i])
                setPadHeld (i, down, false);
        };
        addAndMakeVisible (pad);
    }

    setWantsKeyboardFocus (true);
    lastShownSequenceVersion = player.getActiveSequenceVersion();
    setSize (1120, kSynthViewHeight);
    updatePlayerControls();
    startTimerHz (15);
}

NominalGainAudioProcessorEditor::~NominalGainAudioProcessorEditor()
{
    stopTimer();
    if (renderThread.joinable())
        renderThread.join();
    releaseAllTypedNotes();
    keyboardComponent.releaseChord();
    for (size_t i = 0; i < padChords.size(); ++i)
        stopHeldChord (padChords[i]);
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

void NominalGainAudioProcessorEditor::configureLabel (juce::Label& label, const juce::String& text)
{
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

    auto drawPanel = [&g] (juce::Rectangle<float> panel)
    {
        g.setColour (kPanelColour);
        g.fillRoundedRectangle (panel, 8.0f);
        g.setColour (kBorderColour);
        g.drawRoundedRectangle (panel, 8.0f, 1.0f);
    };

    static const char* const titles[kNumPanels] = { "OSCILLATOR", "FILTER", "FILTER ENVELOPE", "AMP ENVELOPE & OUTPUT",
                                                    "MODULATION", "REVERB", "DELAY", "SIDECHAIN & TEMPO" };
    for (int i = 0; i < kNumPanels && ! showingPianoRoll; ++i)
    {
        const auto col = getPanelArea (i).toFloat();
        drawPanel (col);
        g.setColour (kTextPrimary);
        g.setFont (juce::FontOptions (12.5f, juce::Font::bold));
        g.drawText (titles[i], col.reduced (12, 10).removeFromTop (18), juce::Justification::centredLeft);
    }

    drawPanel (getPlayerBarArea().toFloat());
    drawPanel (getChordBarArea().toFloat());

    // Playback progress
    if (! progressBounds.isEmpty())
    {
        const auto track = progressBounds.toFloat().withSizeKeepingCentre ((float) progressBounds.getWidth(), 6.0f);
        g.setColour (kBgColour);
        g.fillRoundedRectangle (track, 3.0f);

        const auto& player = audioProcessor.getMidiFilePlayer();
        const double duration = player.getDurationSeconds();
        if (player.hasLoadedSequence() && duration > 0.0)
        {
            const float fraction = (float) juce::jlimit (0.0, 1.0, player.getPositionSeconds() / duration);
            g.setColour (kAccentColour);
            g.fillRoundedRectangle (track.withWidth (track.getWidth() * fraction), 3.0f);
        }
    }
}

juce::Rectangle<int> NominalGainAudioProcessorEditor::getContentArea() const
{
    auto area = getLocalBounds();
    area.removeFromBottom (kKeyboardHeight + kChordBarHeight + kPlayerBarHeight);
    return area.withTrimmedTop (60).reduced (16, 4);
}

juce::Rectangle<int> NominalGainAudioProcessorEditor::getPanelArea (int index) const
{
    // Two rows of four panels: sound sources on top (up to 6 control rows),
    // modulation + FX + sidechain/tempo below (up to 5 rows).
    const auto content = getContentArea();
    constexpr int gap = 12;
    const int colWidth = (content.getWidth() - (kNumColumns - 1) * gap) / kNumColumns;
    const int topHeight = (content.getHeight() - gap) * 5 / 9;

    const int row = index / kNumColumns;
    const int col = index % kNumColumns;
    auto rowArea = row == 0 ? content.withHeight (topHeight)
                            : content.withTrimmedTop (topHeight + gap);
    return rowArea.withX (content.getX() + col * (colWidth + gap)).withWidth (colWidth);
}

juce::Rectangle<int> NominalGainAudioProcessorEditor::getPlayerBarArea() const
{
    auto area = getLocalBounds();
    area.removeFromBottom (kKeyboardHeight + kChordBarHeight);
    return area.removeFromBottom (kPlayerBarHeight).reduced (16, 4);
}

juce::Rectangle<int> NominalGainAudioProcessorEditor::getChordBarArea() const
{
    auto area = getLocalBounds();
    area.removeFromBottom (kKeyboardHeight);
    return area.removeFromBottom (kChordBarHeight).reduced (16, 4);
}

void NominalGainAudioProcessorEditor::resized()
{
    presetBox.setBounds (172, 10, 260, 26);
    savePresetButton.setBounds (440, 10, 76, 26);

    const int toggleX = getWidth() - 240 - 16 - 176;
    synthViewButton.setBounds (toggleX, 10, 80, 26);
    pianoRollViewButton.setBounds (toggleX + 80, 10, 96, 26);
    pianoRoll->setBounds (getContentArea());
    octaveBadge.setBounds (getWidth() - 240, 10, 222, 26);

    keyboardComponent.setBounds (getLocalBounds().removeFromBottom (kKeyboardHeight).reduced (16, 8));
    keyboardComponent.setKeyWidth ((float) keyboardComponent.getWidth() / 36.0f); // C2..C7 = 36 white keys

    auto bar = getPlayerBarArea().reduced (10, 7);
    loadMidiButton.setBounds (bar.removeFromLeft (104));
    bar.removeFromLeft (8);
    playStopButton.setBounds (bar.removeFromLeft (72));
    bar.removeFromLeft (10);
    loopButton.setBounds (bar.removeFromLeft (68));
    bar.removeFromLeft (8);
    renderWavButton.setBounds (bar.removeFromLeft (108));
    bar.removeFromLeft (10);
    midiTimeLabel.setBounds (bar.removeFromRight (110));
    bar.removeFromRight (8);
    progressBounds = bar.removeFromRight (210);
    bar.removeFromRight (12);
    midiFileLabel.setBounds (bar);

    auto chordBar = getChordBarArea().reduced (10, 6);
    chordModeLabel.setBounds (chordBar.removeFromLeft (62));
    chordNoteButton.setBounds (chordBar.removeFromLeft (64));
    chordMajorButton.setBounds (chordBar.removeFromLeft (64));
    chordMinorButton.setBounds (chordBar.removeFromLeft (64));
    for (size_t i = padButtons.size(); i-- > 0;)
    {
        padButtons[i].setBounds (chordBar.removeFromRight (64));
        if (i > 0)
            chordBar.removeFromRight (6);
    }
    chordBar.removeFromRight (10);
    progressionLabel.setBounds (chordBar.removeFromRight (180));

    std::array<juce::Rectangle<int>, kNumPanels> panels;
    for (int i = 0; i < kNumPanels; ++i)
    {
        panels[(size_t) i] = getPanelArea (i).reduced (12, 10);
        panels[(size_t) i].removeFromTop (24);
    }

    auto placeRow = [] (juce::Rectangle<int>& col, juce::Label& lbl, juce::Component& comp)
    {
        auto row = col.removeFromTop (26);
        lbl.setBounds (row.removeFromLeft (66));
        comp.setBounds (row);
        col.removeFromTop (6);
    };

    auto& osc = panels[0];
    placeRow (osc, waveformLabel, waveformBox);
    placeRow (osc, unisonVoicesLabel, unisonVoicesSlider);
    placeRow (osc, unisonDetuneLabel, unisonDetuneSlider);
    placeRow (osc, stereoSpreadLabel, stereoSpreadSlider);
    placeRow (osc, midLayerLabel, midLayerSlider);

    auto& filter = panels[1];
    placeRow (filter, filterTypeLabel, filterTypeBox);
    placeRow (filter, cutoffLabel, cutoffSlider);
    placeRow (filter, resonanceLabel, resonanceSlider);
    placeRow (filter, filterEnvAmountLabel, filterEnvAmountSlider);
    placeRow (filter, velocityToFilterLabel, velocityToFilterSlider);
    placeRow (filter, driveLabel, driveSlider);

    auto& filterEnv = panels[2];
    placeRow (filterEnv, filterAttackLabel, filterAttackSlider);
    placeRow (filterEnv, filterDecayLabel, filterDecaySlider);
    placeRow (filterEnv, filterSustainLabel, filterSustainSlider);
    placeRow (filterEnv, filterReleaseLabel, filterReleaseSlider);

    auto& amp = panels[3];
    placeRow (amp, ampAttackLabel, ampAttackSlider);
    placeRow (amp, ampDecayLabel, ampDecaySlider);
    placeRow (amp, ampSustainLabel, ampSustainSlider);
    placeRow (amp, ampReleaseLabel, ampReleaseSlider);
    placeRow (amp, outputGainLabel, outputGainSlider);

    auto& mod = panels[4];
    placeRow (mod, pitchEnvAmountLabel, pitchEnvAmountSlider);
    placeRow (mod, pitchEnvDecayLabel, pitchEnvDecaySlider);
    placeRow (mod, lfoRateLabel, lfoRateSlider);
    placeRow (mod, lfoToPitchLabel, lfoToPitchSlider);
    placeRow (mod, lfoToFilterLabel, lfoToFilterSlider);

    auto& rev = panels[5];
    placeRow (rev, reverbEnabledLabel, reverbEnabledButton);
    placeRow (rev, reverbMixLabel, reverbMixSlider);
    placeRow (rev, reverbSizeLabel, reverbSizeSlider);
    placeRow (rev, reverbLowCutLabel, reverbLowCutSlider);

    auto& delay = panels[6];
    placeRow (delay, delayEnabledLabel, delayEnabledButton);
    placeRow (delay, delayDivisionLabel, delayDivisionBox);
    placeRow (delay, delayFeedbackLabel, delayFeedbackSlider);
    placeRow (delay, delayMixLabel, delayMixSlider);

    auto& sidechainTempo = panels[7];
    placeRow (sidechainTempo, sidechainEnabledLabel, sidechainEnabledButton);
    placeRow (sidechainTempo, sidechainDepthLabel, sidechainDepthSlider);
    placeRow (sidechainTempo, tempoSourceLabel, tempoSourceBox);
    placeRow (sidechainTempo, tempoLabel, tempoSlider);
    tempoStatusLabel.setBounds (sidechainTempo.removeFromTop (24));
}

void NominalGainAudioProcessorEditor::rebuildPresetMenu (int idToSelect)
{
    presetBox.clear (juce::dontSendNotification);
    presetBox.addSectionHeading ("Factory");
    for (int i = 0; i < NominalGainAudioProcessor::kNumFactoryPresets; ++i)
        presetBox.addItem (audioProcessor.getProgramName (i), i + 1);

    userPresetFiles = PresetFile::listPresets (PresetFile::getDefaultDirectory());
    if (! userPresetFiles.isEmpty())
    {
        presetBox.addSeparator();
        presetBox.addSectionHeading ("User");
        for (int i = 0; i < userPresetFiles.size(); ++i)
            presetBox.addItem (userPresetFiles.getReference (i).getFileNameWithoutExtension(), kUserPresetIdBase + i);
    }

    presetBox.setSelectedId (idToSelect, juce::dontSendNotification);
}

void NominalGainAudioProcessorEditor::applySelectedPreset()
{
    const int id = presetBox.getSelectedId();
    if (id >= 1 && id <= NominalGainAudioProcessor::kNumFactoryPresets)
    {
        audioProcessor.applyPreset (id - 1);
        return;
    }

    const int userIndex = id - kUserPresetIdBase;
    if (userIndex < 0 || userIndex >= userPresetFiles.size())
        return;

    juce::String error;
    const auto& file = userPresetFiles.getReference (userIndex);
    if (const auto preset = PresetFile::load (file, &error))
        audioProcessor.applySynthParameters (preset->params);
    else
        midiFileLabel.setText ("Preset not loaded: " + error, juce::dontSendNotification);
}

void NominalGainAudioProcessorEditor::launchSavePresetDialog()
{
    const int userIndex = presetBox.getSelectedId() - kUserPresetIdBase;
    const auto suggestion = (userIndex >= 0 && userIndex < userPresetFiles.size()) ? presetBox.getText()
                                                                                    : juce::String ("My Preset");

    savePresetWindow = std::make_unique<juce::AlertWindow> ("Save preset",
                                                            "Name for the current sound:",
                                                            juce::MessageBoxIconType::NoIcon,
                                                            this);
    savePresetWindow->addTextEditor ("name", suggestion);
    savePresetWindow->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    savePresetWindow->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<NominalGainAudioProcessorEditor> safeThis (this);
    savePresetWindow->enterModalState (true, juce::ModalCallbackFunction::create ([safeThis] (int result)
    {
        if (safeThis == nullptr || safeThis->savePresetWindow == nullptr)
            return;
        const auto name = safeThis->savePresetWindow->getTextEditorContents ("name").trim();
        safeThis->savePresetWindow.reset();
        if (result == 1 && name.isNotEmpty())
            safeThis->saveUserPreset (name, false);
    }), false);
}

void NominalGainAudioProcessorEditor::saveUserPreset (const juce::String& name, bool allowOverwrite)
{
    const auto file = PresetFile::fileForName (PresetFile::getDefaultDirectory(), name);
    if (file.existsAsFile() && ! allowOverwrite)
    {
        juce::Component::SafePointer<NominalGainAudioProcessorEditor> safeThis (this);
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Replace preset?")
                                          .withMessage ("A preset named \"" + file.getFileNameWithoutExtension()
                                                        + "\" already exists. Replace it?")
                                          .withButton ("Replace")
                                          .withButton ("Cancel")
                                          .withAssociatedComponent (this),
                                      [safeThis, name] (int result)
                                      {
                                          if (safeThis != nullptr && result == 1)
                                              safeThis->saveUserPreset (name, true);
                                      });
        return;
    }

    juce::String error;
    if (! PresetFile::save (file, name, audioProcessor.getParametersSnapshot(), &error))
    {
        midiFileLabel.setText ("Preset not saved: " + error, juce::dontSendNotification);
        return;
    }

    rebuildPresetMenu (0);
    const int index = userPresetFiles.indexOf (file);
    presetBox.setSelectedId (index >= 0 ? kUserPresetIdBase + index : 0, juce::dontSendNotification);
    midiFileLabel.setText ("Saved preset " + file.getFileName(), juce::dontSendNotification);
}

void NominalGainAudioProcessorEditor::updateTempoStatus()
{
    using Origin = NominalGainAudioProcessor::TempoOrigin;
    const auto origin = audioProcessor.getEffectiveTempoOrigin();
    const char* from = origin == Origin::host ? "host" : origin == Origin::pattern ? "pattern" : "manual";
    tempoStatusLabel.setText ("Using " + juce::String (audioProcessor.getEffectiveTempoBpm(), 1)
                                  + " BPM (" + from + ")",
                              juce::dontSendNotification);
}

void NominalGainAudioProcessorEditor::launchMidiFileChooser()
{
    midiFileChooser = std::make_unique<juce::FileChooser> ("Load MIDI file", juce::File(), "*.mid;*.midi");
    midiFileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                  [this] (const juce::FileChooser& chooser)
                                  {
                                      const auto file = chooser.getResult();
                                      if (file == juce::File())
                                          return;

                                      if (audioProcessor.getMidiFilePlayer().loadFromFile (file))
                                      {
                                          lastLoadedMidiFile = file;
                                          midiFileLabel.setText (file.getFileName(), juce::dontSendNotification);
                                      }
                                      else
                                      {
                                          midiFileLabel.setText ("Could not read " + file.getFileName(),
                                                                 juce::dontSendNotification);
                                      }
                                      updatePlayerControls();
                                  });
}

void NominalGainAudioProcessorEditor::launchWavRenderChooser()
{
    if (renderInProgress.load (std::memory_order_acquire))
        return;

    const auto sequence = audioProcessor.getMidiFilePlayer().getActiveSequenceSnapshot();
    if (sequence == nullptr || sequence->events.empty())
        return;

    juce::File initialTarget = juce::File::getCurrentWorkingDirectory();
    if (lastLoadedMidiFile != juce::File() && lastLoadedMidiFile.getFileName() == sequence->fileName)
    {
        initialTarget = lastLoadedMidiFile.getParentDirectory().getChildFile (
            lastLoadedMidiFile.getFileNameWithoutExtension() + "_render.wav");
    }
    else
    {
        const auto baseName = juce::File (sequence->fileName).getFileNameWithoutExtension();
        initialTarget = initialTarget.getChildFile ((baseName.isNotEmpty() ? baseName : "nominalgain") + "_render.wav");
    }

    wavExportChooser = std::make_unique<juce::FileChooser> ("Render sequence to WAV", initialTarget, "*.wav");
    wavExportChooser->launchAsync (
        juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
            | juce::FileBrowserComponent::warnAboutOverwriting,
        [this, sequence] (const juce::FileChooser& chooser)
        {
            auto outFile = chooser.getResult();
            if (outFile == juce::File())
                return;

            if (outFile.getFileExtension().isEmpty())
                outFile = outFile.withFileExtension (".wav");

            if (renderThread.joinable())
                renderThread.join();

            renderInProgress.store (true, std::memory_order_release);
            updatePlayerControls();

            auto params = audioProcessor.getParametersSnapshot();
            params.tempoBpm = static_cast<float> (audioProcessor.getEffectiveTempoBpm());
            const double sampleRate = audioProcessor.getActiveSampleRate();
            juce::Component::SafePointer<NominalGainAudioProcessorEditor> safeThis (this);

            renderThread = std::thread ([safeThis, sequence, params, sampleRate, outFile]
            {
                juce::String error;
                int renderedSamples = 0;
                double renderedDuration = 0.0;
                const bool ok = nominalgain::plugin::OfflineWavRenderer::renderEventsToWavFile (
                    sequence->events,
                    sequence->durationSeconds,
                    -1.0,
                    sampleRate,
                    params,
                    outFile,
                    &renderedSamples,
                    &renderedDuration,
                    &error);

                juce::MessageManager::callAsync ([safeThis, outFile, ok, error, renderedDuration]
                {
                    if (safeThis == nullptr)
                        return;

                    safeThis->renderInProgress.store (false, std::memory_order_release);
                    if (ok)
                    {
                        safeThis->midiFileLabel.setText (
                            "Saved " + outFile.getFileName() + " (" + formatTime (renderedDuration) + ")",
                            juce::dontSendNotification);
                    }
                    else
                    {
                        safeThis->midiFileLabel.setText (
                            error.isNotEmpty() ? error : "Render failed",
                            juce::dontSendNotification);
                    }
                    safeThis->updatePlayerControls();
                });
            });
        });
}

void NominalGainAudioProcessorEditor::updatePlayerControls()
{
    const auto& player = audioProcessor.getMidiFilePlayer();
    const bool loaded = player.hasPlayableSequence();
    const bool rendering = renderInProgress.load (std::memory_order_acquire);

    playStopButton.setEnabled (loaded);
    playStopButton.setButtonText (player.isPlaying() ? "Stop" : "Play");

    renderWavButton.setEnabled (loaded && ! rendering);
    renderWavButton.setButtonText (rendering ? "Rendering..." : "Render WAV...");

    midiTimeLabel.setText (loaded ? formatTime (player.getPositionSeconds()) + " / " + formatTime (player.getDurationSeconds())
                                  : juce::String ("--:-- / --:--"),
                           juce::dontSendNotification);
    repaint (progressBounds);
}

juce::String NominalGainAudioProcessorEditor::formatTime (double seconds)
{
    const int totalTenths = (int) std::floor (std::max (0.0, seconds) * 10.0);
    const int minutes = totalTenths / 600;
    const int secs = (totalTenths / 10) % 60;
    return juce::String (minutes) + ":" + juce::String (secs).paddedLeft ('0', 2) + "." + juce::String (totalTenths % 10);
}

bool NominalGainAudioProcessorEditor::keyPressed (const juce::KeyPress& key)
{
    // Delete/Backspace edit the Piano Roll; they never reach musical typing.
    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        return showingPianoRoll && pianoRoll->deleteSelectedNote();

    const int code = std::toupper (key.getKeyCode());

    if (code >= '1' && code < '1' + (int) padButtons.size())
    {
        const auto padIndex = (size_t) (code - '1');
        if (! padHeldByKey[padIndex])
            setPadHeld (padIndex, true, true);
        return true;
    }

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
            if (activeTypedChords[i].count == 0)
            {
                const int note = juce::jlimit (0, 127, baseOctaveMidi + kKeyMappings[i].semitoneOffset);
                startHeldChord (activeTypedChords[i], nominalgain::plugin::makeChord (note, chordMode));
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
        if (activeTypedChords[i].count > 0)
        {
            const int mapped = kKeyMappings[i].keyCode;
            if (! juce::KeyPress::isKeyCurrentlyDown (mapped)
                && ! juce::KeyPress::isKeyCurrentlyDown (std::tolower (mapped)))
            {
                stopHeldChord (activeTypedChords[i]);
                handled = true;
            }
        }
    }

    for (size_t i = 0; i < padHeldByKey.size(); ++i)
    {
        if (padHeldByKey[i] && ! juce::KeyPress::isKeyCurrentlyDown ('1' + (int) i))
        {
            setPadHeld (i, false, true);
            handled = true;
        }
    }
    return handled;
}

void NominalGainAudioProcessorEditor::timerCallback()
{
    // Show the name of whatever the player has (a .mid, or the Piano Roll pattern) when it changes.
    const auto& player = audioProcessor.getMidiFilePlayer();
    if (const auto version = player.getActiveSequenceVersion(); version != lastShownSequenceVersion)
    {
        lastShownSequenceVersion = version;
        if (version != 0 && ! renderInProgress.load (std::memory_order_acquire))
            midiFileLabel.setText (player.getLoadedFileName(), juce::dontSendNotification);
    }

    updatePlayerControls();
    if (! showingPianoRoll)
        updateTempoStatus();

    if (! hasKeyboardFocus (true))
    {
        if (auto* peer = getPeer(); peer != nullptr && peer->isFocused())
            grabKeyboardFocus();
    }
}

void NominalGainAudioProcessorEditor::releaseAllTypedNotes()
{
    for (auto& held : activeTypedChords)
        stopHeldChord (held);
}

void NominalGainAudioProcessorEditor::startHeldChord (nominalgain::plugin::ChordNotes& held,
                                                      const nominalgain::plugin::ChordNotes& chord)
{
    // Press the new notes before releasing the old ones, so notes the two chords share keep sounding.
    auto& state = audioProcessor.getKeyboardState();
    for (int i = 0; i < chord.count; ++i)
        if (chordNoteCounter.press (chord.notes[(size_t) i]))
            state.noteOn (1, chord.notes[(size_t) i], kChordVelocity);

    const auto previous = held;
    held = chord;
    for (int i = 0; i < previous.count; ++i)
        if (chordNoteCounter.release (previous.notes[(size_t) i]))
            state.noteOff (1, previous.notes[(size_t) i], 0.0f);
}

void NominalGainAudioProcessorEditor::stopHeldChord (nominalgain::plugin::ChordNotes& held)
{
    startHeldChord (held, {});
}

void NominalGainAudioProcessorEditor::setChordMode (nominalgain::plugin::ChordType mode)
{
    chordMode = mode;
    chordNoteButton.setToggleState (mode == nominalgain::plugin::ChordType::single, juce::dontSendNotification);
    chordMajorButton.setToggleState (mode == nominalgain::plugin::ChordType::major, juce::dontSendNotification);
    chordMinorButton.setToggleState (mode == nominalgain::plugin::ChordType::minor, juce::dontSendNotification);
}

void NominalGainAudioProcessorEditor::setPadHeld (size_t padIndex, bool isDown, bool fromKey)
{
    (fromKey ? padHeldByKey : padHeldByMouse)[padIndex] = isDown;
    const bool shouldSound = padHeldByKey[padIndex] || padHeldByMouse[padIndex];
    const bool sounding = padChords[padIndex].count > 0;

    if (shouldSound && ! sounding)
    {
        const auto& pad = nominalgain::plugin::kProgressionPads[padIndex];
        startHeldChord (padChords[padIndex], nominalgain::plugin::makeChord (pad.root, pad.type));
    }
    else if (! shouldSound && sounding)
    {
        stopHeldChord (padChords[padIndex]);
    }

    // Light the pad while it sounds (also when played from keys 1-4).
    padButtons[padIndex].setToggleState (shouldSound, juce::dontSendNotification);
}

std::vector<juce::Component*> NominalGainAudioProcessorEditor::getSynthViewComponents()
{
    return { &waveformBox, &filterTypeBox, &waveformLabel, &filterTypeLabel,
             &cutoffSlider, &resonanceSlider, &filterEnvAmountSlider, &velocityToFilterSlider, &driveSlider,
             &filterAttackSlider, &filterDecaySlider, &filterSustainSlider, &filterReleaseSlider,
             &ampAttackSlider, &ampDecaySlider, &ampSustainSlider, &ampReleaseSlider, &outputGainSlider,
             &reverbEnabledButton, &reverbMixSlider, &reverbSizeSlider,
             &reverbEnabledLabel, &reverbMixLabel, &reverbSizeLabel,
             &reverbLowCutSlider, &reverbLowCutLabel,
             &unisonVoicesSlider, &unisonDetuneSlider, &stereoSpreadSlider, &midLayerSlider,
             &unisonVoicesLabel, &unisonDetuneLabel, &stereoSpreadLabel, &midLayerLabel,
             &pitchEnvAmountSlider, &pitchEnvDecaySlider, &lfoRateSlider, &lfoToPitchSlider, &lfoToFilterSlider,
             &pitchEnvAmountLabel, &pitchEnvDecayLabel, &lfoRateLabel, &lfoToPitchLabel, &lfoToFilterLabel,
             &delayEnabledButton, &delayDivisionBox, &delayFeedbackSlider, &delayMixSlider,
             &delayEnabledLabel, &delayDivisionLabel, &delayFeedbackLabel, &delayMixLabel,
             &sidechainEnabledButton, &sidechainDepthSlider, &sidechainEnabledLabel, &sidechainDepthLabel,
             &tempoSourceBox, &tempoSlider, &tempoSourceLabel, &tempoLabel, &tempoStatusLabel,
             &cutoffLabel, &resonanceLabel, &filterEnvAmountLabel, &velocityToFilterLabel, &driveLabel,
             &filterAttackLabel, &filterDecayLabel, &filterSustainLabel, &filterReleaseLabel,
             &ampAttackLabel, &ampDecayLabel, &ampSustainLabel, &ampReleaseLabel, &outputGainLabel };
}

void NominalGainAudioProcessorEditor::setPianoRollVisible (bool shouldShow)
{
    if (shouldShow == showingPianoRoll)
        return;

    showingPianoRoll = shouldShow;
    for (auto* c : getSynthViewComponents())
        c->setVisible (! shouldShow);

    synthViewButton.setToggleState (! shouldShow, juce::dontSendNotification);
    pianoRollViewButton.setToggleState (shouldShow, juce::dontSendNotification);

    if (shouldShow)
    {
        // Make the pattern the player's sequence, unless something else is playing right now.
        auto& player = audioProcessor.getMidiFilePlayer();
        if (! audioProcessor.isNogActiveInPlayer() && ! player.isPlaying())
            audioProcessor.pushNogToPlayer (false);
    }

    setSize (getWidth(), shouldShow ? kPianoRollViewHeight : kSynthViewHeight);
    resized();
    pianoRoll->setVisible (shouldShow);
    grabKeyboardFocus();
    repaint();
}
