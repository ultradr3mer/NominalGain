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

    configureSlider (reverbMixSlider, reverbMixLabel, "Mix");
    configureSlider (reverbSizeSlider, reverbSizeLabel, "Size");
    reverbEnabledLabel.setText ("Reverb", juce::dontSendNotification);
    reverbEnabledLabel.setColour (juce::Label::textColourId, kTextSecondary);
    reverbEnabledLabel.setFont (juce::FontOptions (12.0f));
    addAndMakeVisible (reverbEnabledLabel);

    for (auto* toggle : { &reverbEnabledButton, &loopButton })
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

    static const char* const titles[kNumColumns] = { "OSCILLATOR & FILTER", "FILTER ENVELOPE",
                                                     "AMP ENVELOPE & OUTPUT", "REVERB" };
    for (int i = 0; i < kNumColumns && ! showingPianoRoll; ++i)
    {
        const auto col = getColumnArea (i).toFloat();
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

juce::Rectangle<int> NominalGainAudioProcessorEditor::getColumnArea (int index) const
{
    const auto content = getContentArea();
    constexpr int gap = 12;
    const int colWidth = (content.getWidth() - (kNumColumns - 1) * gap) / kNumColumns;
    return content.withX (content.getX() + index * (colWidth + gap)).withWidth (colWidth);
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
    referencePluckButton.setBounds (190, 10, 130, 26);
    openSawButton.setBounds (328, 10, 96, 26);

    const int toggleX = getWidth() / 2 - 60;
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

    auto col1 = getColumnArea (0).reduced (12, 10);
    auto col2 = getColumnArea (1).reduced (12, 10);
    auto col3 = getColumnArea (2).reduced (12, 10);
    auto col4 = getColumnArea (3).reduced (12, 10);

    for (auto* col : { &col1, &col2, &col3, &col4 })
        col->removeFromTop (24);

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

    placeRow (col4, reverbEnabledLabel, reverbEnabledButton);
    placeRow (col4, reverbMixLabel, reverbMixSlider);
    placeRow (col4, reverbSizeLabel, reverbSizeSlider);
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

            const auto params = audioProcessor.getParametersSnapshot();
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
             &cutoffSlider, &resonanceSlider, &filterEnvAmountSlider, &velocityToFilterSlider,
             &filterAttackSlider, &filterDecaySlider, &filterSustainSlider, &filterReleaseSlider,
             &ampAttackSlider, &ampDecaySlider, &ampSustainSlider, &ampReleaseSlider, &outputGainSlider,
             &reverbEnabledButton, &reverbMixSlider, &reverbSizeSlider,
             &reverbEnabledLabel, &reverbMixLabel, &reverbSizeLabel,
             &cutoffLabel, &resonanceLabel, &filterEnvAmountLabel, &velocityToFilterLabel,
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
