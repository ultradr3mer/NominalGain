#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <thread>
#include <vector>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include "plugin/Chords.h"
#include "plugin/PluginProcessor.h"
#include "plugin/PresetFile.h"
#include "ui/ChordKeyboardComponent.h"
#include "ui/PianoRollComponent.h"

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
    void configureLabel (juce::Label& label, const juce::String& text);
    void updateTempoStatus();
    void releaseAllTypedNotes();

    // Chords: every source (mouse on the keyboard, each typed key, each pad) holds
    // its own notes; NoteRefCounter keeps shared notes on until the last release.
    void startHeldChord (nominalgain::plugin::ChordNotes& held, const nominalgain::plugin::ChordNotes& chord);
    void stopHeldChord (nominalgain::plugin::ChordNotes& held);
    nominalgain::plugin::ChordType getChordMode() const noexcept { return chordMode; }
    void setChordMode (nominalgain::plugin::ChordType mode);
    void setPadHeld (size_t padIndex, bool isDown, bool fromKey);
    juce::Rectangle<int> getChordBarArea() const;

    // Presets: factory presets + user presets (*.ngpreset in PresetFile::getDefaultDirectory()).
    void rebuildPresetMenu (int idToSelect);
    void applySelectedPreset();
    void launchSavePresetDialog();
    void saveUserPreset (const juce::String& name, bool allowOverwrite);

    void launchMidiFileChooser();
    void launchWavRenderChooser();
    void updatePlayerControls();
    void setPianoRollVisible (bool shouldShow);
    std::vector<juce::Component*> getSynthViewComponents();
    juce::Rectangle<int> getContentArea() const;
    juce::Rectangle<int> getPanelArea (int index) const;
    juce::Rectangle<int> getPlayerBarArea() const;
    static juce::String formatTime (double seconds);

    static constexpr int kNumColumns = 4;
    static constexpr int kNumPanels = 8; // 2 rows x 4 columns
    static constexpr int kKeyboardHeight = 104;
    static constexpr int kPlayerBarHeight = 48;
    static constexpr int kChordBarHeight = 44;
    static constexpr int kSynthViewHeight = 732;
    static constexpr int kPianoRollViewHeight = 744;
    static constexpr float kChordVelocity = 0.85f;

    NominalGainAudioProcessor& audioProcessor;

    juce::ComboBox waveformBox;
    juce::ComboBox filterTypeBox;
    juce::Label waveformLabel;
    juce::Label filterTypeLabel;

    juce::TextButton synthViewButton { "Synth" };
    juce::TextButton pianoRollViewButton { "Piano Roll" };
    std::unique_ptr<PianoRollComponent> pianoRoll;
    bool showingPianoRoll { false };
    std::uint64_t lastShownSequenceVersion { 0 };

    static constexpr int kUserPresetIdBase = 1000; // combo item IDs: factory 1..N, user presets from here
    juce::ComboBox presetBox;
    juce::TextButton savePresetButton { "Save..." };
    juce::Array<juce::File> userPresetFiles;
    std::unique_ptr<juce::AlertWindow> savePresetWindow;

    // Oscillator: unison / supersaw
    juce::Slider unisonVoicesSlider;
    juce::Slider unisonDetuneSlider;
    juce::Slider stereoSpreadSlider;
    juce::Slider midLayerSlider;
    juce::Label unisonVoicesLabel;
    juce::Label unisonDetuneLabel;
    juce::Label stereoSpreadLabel;
    juce::Label midLayerLabel;

    // Modulation: pitch envelope + sine LFO
    juce::Slider pitchEnvAmountSlider;
    juce::Slider pitchEnvDecaySlider;
    juce::Slider lfoRateSlider;
    juce::Slider lfoToPitchSlider;
    juce::Slider lfoToFilterSlider;
    juce::Label pitchEnvAmountLabel;
    juce::Label pitchEnvDecayLabel;
    juce::Label lfoRateLabel;
    juce::Label lfoToPitchLabel;
    juce::Label lfoToFilterLabel;

    // Delay
    juce::ToggleButton delayEnabledButton { "On" };
    juce::ComboBox delayDivisionBox;
    juce::Slider delayFeedbackSlider;
    juce::Slider delayMixSlider;
    juce::Label delayEnabledLabel;
    juce::Label delayDivisionLabel;
    juce::Label delayFeedbackLabel;
    juce::Label delayMixLabel;

    // Sidechain + tempo
    juce::ToggleButton sidechainEnabledButton { "On" };
    juce::Slider sidechainDepthSlider;
    juce::Label sidechainEnabledLabel;
    juce::Label sidechainDepthLabel;
    juce::ComboBox tempoSourceBox;
    juce::Slider tempoSlider;
    juce::Label tempoSourceLabel;
    juce::Label tempoLabel;
    juce::Label tempoStatusLabel;

    juce::Slider cutoffSlider;
    juce::Slider resonanceSlider;
    juce::Slider filterEnvAmountSlider;
    juce::Slider velocityToFilterSlider;
    juce::Slider driveSlider;

    juce::Slider filterAttackSlider;
    juce::Slider filterDecaySlider;
    juce::Slider filterSustainSlider;
    juce::Slider filterReleaseSlider;

    juce::Slider ampAttackSlider;
    juce::Slider ampDecaySlider;
    juce::Slider ampSustainSlider;
    juce::Slider ampReleaseSlider;
    juce::Slider outputGainSlider;

    juce::ToggleButton reverbEnabledButton { "On" };
    juce::Slider reverbMixSlider;
    juce::Slider reverbSizeSlider;
    juce::Slider reverbLowCutSlider;
    juce::Label reverbLowCutLabel;
    juce::Label reverbEnabledLabel;
    juce::Label reverbMixLabel;
    juce::Label reverbSizeLabel;

    juce::TextButton loadMidiButton { "Load MIDI..." };
    juce::TextButton playStopButton { "Play" };
    juce::ToggleButton loopButton { "Loop" };
    juce::TextButton renderWavButton { "Render WAV..." };
    juce::Label midiFileLabel;
    juce::Label midiTimeLabel;
    juce::Rectangle<int> progressBounds;
    std::unique_ptr<juce::FileChooser> midiFileChooser;
    std::unique_ptr<juce::FileChooser> wavExportChooser;
    juce::File lastLoadedMidiFile;
    std::thread renderThread;
    std::atomic<bool> renderInProgress { false };

    juce::Label cutoffLabel;
    juce::Label resonanceLabel;
    juce::Label filterEnvAmountLabel;
    juce::Label velocityToFilterLabel;
    juce::Label driveLabel;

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

    ChordKeyboardComponent keyboardComponent;

    juce::Label chordModeLabel;
    juce::TextButton chordNoteButton { "Note" };
    juce::TextButton chordMajorButton { "Major" };
    juce::TextButton chordMinorButton { "Minor" };
    juce::Label progressionLabel;
    std::array<juce::TextButton, nominalgain::plugin::kProgressionPads.size()> padButtons;
    nominalgain::plugin::ChordType chordMode { nominalgain::plugin::ChordType::single };
    nominalgain::plugin::NoteRefCounter chordNoteCounter;
    nominalgain::plugin::ChordNotes mouseChord;
    std::array<nominalgain::plugin::ChordNotes, nominalgain::plugin::kProgressionPads.size()> padChords {};
    std::array<bool, nominalgain::plugin::kProgressionPads.size()> padHeldByMouse {};
    std::array<bool, nominalgain::plugin::kProgressionPads.size()> padHeldByKey {};

    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> waveformAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> filterTypeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> cutoffAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> resonanceAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterEnvAmountAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> velocityToFilterAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> driveAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterAttackAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterDecayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterSustainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> filterReleaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ampAttackAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ampDecayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ampSustainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> ampReleaseAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputGainAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> reverbEnabledAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> reverbMixAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> reverbSizeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> reverbLowCutAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> unisonVoicesAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> unisonDetuneAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> stereoSpreadAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> midLayerAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchEnvAmountAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> pitchEnvDecayAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lfoRateAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lfoToPitchAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> lfoToFilterAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> delayEnabledAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> delayDivisionAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> delayFeedbackAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> delayMixAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> sidechainEnabledAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> sidechainDepthAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> tempoSourceAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tempoAttachment;

    static constexpr int kNumKeyMappings = 18;
    static constexpr std::array<KeyMapping, kNumKeyMappings> kKeyMappings { {
        { 'A', 0 },  { 'W', 1 },  { 'S', 2 },  { 'E', 3 },  { 'D', 4 },
        { 'F', 5 },  { 'T', 6 },  { 'G', 7 },  { 'Y', 8 },  { 'H', 9 },
        { 'U', 10 }, { 'J', 11 }, { 'K', 12 }, { 'O', 13 }, { 'L', 14 },
        { 'P', 15 }, { ';', 16 }, { '\'', 17 }
    } };

    std::array<nominalgain::plugin::ChordNotes, kKeyMappings.size()> activeTypedChords {};
    int baseOctaveMidi { 60 }; // C4

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (NominalGainAudioProcessorEditor)
};
