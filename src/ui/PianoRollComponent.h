#pragma once

#include <functional>
#include <memory>
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "plugin/PluginProcessor.h"

/**
 * Piano Roll editor for the processor's `.nog` pattern.
 *
 * Toolbar: New / Open .nog... / Save .nog... / Import .mid... / BPM / Bars / Snap / Recall patch.
 * Canvas:  pitch keys (C2..C7, grows to fit imported notes, scrollable), bar/beat grid,
 *          notes, playhead, and a compact velocity lane.
 *
 * Mouse:   click empty cell = add note (drag to set its length), drag body = move (pitch + snapped start),
 *          drag right edge = resize, Shift-drag or velocity lane = velocity,
 *          right-click = delete. Delete/Backspace deletes the selected note.
 *          Wheel = scroll pitch, Shift+wheel = scroll time, Ctrl+wheel = zoom time.
 *
 * Every committed edit is pushed to the MidiFilePlayer (keeping the playhead while playing).
 * Message thread only.
 */
class PianoRollComponent final : public juce::Component,
                                 private juce::Timer,
                                 private juce::ScrollBar::Listener
{
public:
    explicit PianoRollComponent (NominalGainAudioProcessor& processor);
    ~PianoRollComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    /** Re-reads the pattern into the toolbar and canvas (e.g. after state restore). */
    void refreshFromModel();

    /** Deletes the selected note; returns false if nothing was selected. */
    bool deleteSelectedNote();

    /** Shown in the player bar while the pattern is active. */
    std::function<void (const juce::String&)> onStatusMessage;

private:
    class NoteCanvas;

    void timerCallback() override;
    void scrollBarMoved (juce::ScrollBar* bar, double newRangeStart) override;

    void configureButton (juce::TextButton& button);
    void configureSmallLabel (juce::Label& label, const juce::String& text);
    void configureNumberSlider (juce::Slider& slider, double min, double max, double step);

    void newPattern();
    void launchOpenChooser();
    void launchSaveChooser();
    void launchImportChooser();
    void replacePattern (nominalgain::plugin::NogSequence sequence, const juce::String& name);

    /** Pushes the pattern to the player after an edit. */
    void commitEdit();
    void updateScrollBars();
    void updateNameLabel();
    double getSnapBeats() const;

    NominalGainAudioProcessor& audioProcessor;

    juce::TextButton newButton { "New" };
    juce::TextButton openButton { "Open .nog..." };
    juce::TextButton saveButton { "Save .nog..." };
    juce::TextButton importButton { "Import .mid..." };
    juce::Label bpmLabel;
    juce::Slider bpmSlider;
    juce::Label barsLabel;
    juce::Slider barsSlider;
    juce::Label snapLabel;
    juce::ComboBox snapBox;
    juce::ToggleButton recallPatchToggle { "Recall patch" };
    juce::Label nameLabel;

    std::unique_ptr<NoteCanvas> canvas;
    juce::ScrollBar verticalScroll { true };
    juce::ScrollBar horizontalScroll { false };

    std::unique_ptr<juce::FileChooser> fileChooser;
    juce::File lastDirectory;
    bool isUpdatingControls { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRollComponent)
};
