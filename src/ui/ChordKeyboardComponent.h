#pragma once

#include <functional>
#include <juce_audio_utils/juce_audio_utils.h>

// On-screen keyboard that hands mouse clicks to the editor while a chord mode
// (Major / Minor) is active, so the editor can play the whole triad.
// In "Note" mode it behaves exactly like juce::MidiKeyboardComponent.
class ChordKeyboardComponent final : public juce::MidiKeyboardComponent
{
public:
    using juce::MidiKeyboardComponent::MidiKeyboardComponent;

    std::function<bool()> isChordMode;           // true: clicks play chords
    std::function<void (int rootNote)> onChordDown; // a new root (also while dragging)
    std::function<void()> onChordUp;

    void mouseUp (const juce::MouseEvent& e) override
    {
        juce::MidiKeyboardComponent::mouseUp (e);
        releaseChord();
    }

    void releaseChord()
    {
        if (heldRoot < 0)
            return;
        heldRoot = -1;
        if (onChordUp)
            onChordUp();
    }

private:
    bool mouseDownOnKey (int midiNoteNumber, const juce::MouseEvent&) override
    {
        if (! (isChordMode && isChordMode()))
            return true;

        startChord (midiNoteNumber);
        return false;
    }

    bool mouseDraggedToKey (int midiNoteNumber, const juce::MouseEvent&) override
    {
        if (heldRoot < 0)
            return true;

        if (midiNoteNumber != heldRoot)
            startChord (midiNoteNumber);
        return false;
    }

    void startChord (int root)
    {
        heldRoot = root;
        if (onChordDown)
            onChordDown (root);
    }

    int heldRoot { -1 };
};
