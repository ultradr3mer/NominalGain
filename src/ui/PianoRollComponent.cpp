#include "ui/PianoRollComponent.h"

#include <algorithm>
#include <cmath>

namespace
{
const juce::Colour kBgColour       { 0xff181a1f };
const juce::Colour kHeaderColour   { 0xff21242b };
const juce::Colour kPanelColour    { 0xff20232a };
const juce::Colour kBorderColour   { 0xff2f343f };
const juce::Colour kAccentColour   { 0xff4a9eff };
const juce::Colour kTextPrimary    { 0xffe8ecf2 };
const juce::Colour kTextSecondary  { 0xff9aa3b2 };
const juce::Colour kBlackKeyRow    { 0xff1b1d22 };
const juce::Colour kBarLine        { 0xff444b59 };

constexpr int kToolbarHeight = 28;
constexpr int kScrollBarThickness = 10;
constexpr double kMinVelocity = 1.0 / 127.0;

bool isBlackKey (int pitch) noexcept
{
    switch (pitch % 12)
    {
        case 1: case 3: case 6: case 8: case 10: return true;
        default: return false;
    }
}
} // namespace

using nominalgain::plugin::NogNote;
using nominalgain::plugin::NogSequence;

//==============================================================================
class PianoRollComponent::NoteCanvas final : public juce::Component
{
public:
    static constexpr int kKeysWidth = 52;
    static constexpr int kRulerHeight = 20;
    static constexpr int kLaneHeight = 54;
    static constexpr int kLaneGap = 6;
    static constexpr int kRowHeight = 12;
    static constexpr int kDefaultLowPitch = 36;  // C2
    static constexpr int kDefaultHighPitch = 96; // C7
    static constexpr double kMinPxPerBeat = 18.0;

    explicit NoteCanvas (PianoRollComponent& o) : owner (o)
    {
        setWantsKeyboardFocus (true);
        setMouseClickGrabsKeyboardFocus (true);
    }

    ~NoteCanvas() override { stopAudition(); }

    NogSequence& seq() noexcept { return owner.audioProcessor.getNogSequence(); }
    const NogSequence& seq() const noexcept { return owner.audioProcessor.getNogSequence(); }

    //==========================================================================
    // Geometry
    juce::Rectangle<int> getGridArea() const
    {
        auto r = getLocalBounds();
        r.removeFromLeft (kKeysWidth);
        r.removeFromTop (kRulerHeight);
        r.removeFromBottom (kLaneHeight + kLaneGap);
        return r;
    }

    juce::Rectangle<int> getKeysArea() const
    {
        auto r = getLocalBounds();
        r.removeFromTop (kRulerHeight);
        r.removeFromBottom (kLaneHeight + kLaneGap);
        return r.removeFromLeft (kKeysWidth);
    }

    juce::Rectangle<int> getRulerArea() const
    {
        auto r = getLocalBounds().removeFromTop (kRulerHeight);
        r.removeFromLeft (kKeysWidth);
        return r;
    }

    juce::Rectangle<int> getLaneArea() const
    {
        auto r = getLocalBounds().removeFromBottom (kLaneHeight);
        r.removeFromLeft (kKeysWidth);
        return r;
    }

    double getContentBeats() const { return std::max (seq().lengthBeats, seq().getLastNoteEndBeat()); }
    double getContentWidth() const { return getContentBeats() * pxPerBeat; }
    double getContentHeight() const { return static_cast<double> ((highPitch - lowPitch + 1) * kRowHeight); }

    float xForBeat (double beat) const
    {
        return static_cast<float> (getGridArea().getX() + beat * pxPerBeat - scrollX);
    }

    double beatForX (float x) const
    {
        return (static_cast<double> (x) - getGridArea().getX() + scrollX) / pxPerBeat;
    }

    float yForPitch (int pitch) const
    {
        return static_cast<float> (getGridArea().getY() + (highPitch - pitch) * kRowHeight - scrollY);
    }

    int pitchForY (float y) const
    {
        return highPitch - static_cast<int> (std::floor ((static_cast<double> (y) - getGridArea().getY() + scrollY) / kRowHeight));
    }

    juce::Rectangle<float> noteRect (const NogNote& n) const
    {
        const float x1 = xForBeat (n.startBeat);
        const float x2 = xForBeat (n.getEndBeat());
        return { x1, yForPitch (n.pitch) + 1.0f, std::max (3.0f, x2 - x1 - 1.0f), static_cast<float> (kRowHeight - 2) };
    }

    void updateMetrics()
    {
        lowPitch = kDefaultLowPitch;
        highPitch = kDefaultHighPitch;
        for (const auto& n : seq().notes)
        {
            lowPitch = std::min (lowPitch, n.pitch);
            highPitch = std::max (highPitch, n.pitch);
        }

        const auto grid = getGridArea();
        const double fit = grid.getWidth() > 0 ? grid.getWidth() / getContentBeats() : kMinPxPerBeat;
        pxPerBeat = std::max (kMinPxPerBeat, fit * zoom);
        if (selected >= static_cast<int> (seq().notes.size()))
            selected = -1;
        clampScroll();
    }

    void clampScroll()
    {
        const auto grid = getGridArea();
        scrollX = juce::jlimit (0.0, std::max (0.0, getContentWidth() - grid.getWidth()), scrollX);
        scrollY = juce::jlimit (0.0, std::max (0.0, getContentHeight() - grid.getHeight()), scrollY);
    }

    void centreOnNotes()
    {
        double centrePitch = 66.0;
        if (! seq().notes.empty())
        {
            int lo = 127, hi = 0;
            for (const auto& n : seq().notes)
            {
                lo = std::min (lo, n.pitch);
                hi = std::max (hi, n.pitch);
            }
            centrePitch = 0.5 * (lo + hi);
        }
        scrollY = (highPitch - centrePitch) * kRowHeight - getGridArea().getHeight() * 0.5 + kRowHeight * 0.5;
        scrollX = 0.0;
        zoom = 1.0;
        updateMetrics();
        clampScroll();
    }

    void setPlayheadBeat (double beat)
    {
        if (std::abs (beat - playheadBeat) < 1.0e-6)
            return;

        repaintPlayheadColumn (playheadBeat);
        playheadBeat = beat;

        // Page-follow while playing.
        const auto grid = getGridArea();
        if (beat >= 0.0 && dragMode == DragMode::none)
        {
            const float x = xForBeat (beat);
            if (x < grid.getX() || x > grid.getRight() - 4)
            {
                scrollX = beat * pxPerBeat - 8.0;
                clampScroll();
                owner.updateScrollBars();
                repaint();
                return;
            }
        }
        repaintPlayheadColumn (playheadBeat);
    }

    //==========================================================================
    void paint (juce::Graphics& g) override
    {
        g.fillAll (kBgColour);
        paintGrid (g);
        paintKeys (g);
        paintRuler (g);
        paintLane (g);
    }

    void paintGrid (juce::Graphics& g)
    {
        const auto grid = getGridArea();
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (grid);

        // Pitch rows
        for (int p = highPitch; p >= lowPitch; --p)
        {
            const float y = yForPitch (p);
            if (y > grid.getBottom() || y + kRowHeight < grid.getY())
                continue;

            g.setColour (isBlackKey (p) ? kBlackKeyRow : kPanelColour);
            g.fillRect (static_cast<float> (grid.getX()), y, static_cast<float> (grid.getWidth()), static_cast<float> (kRowHeight));

            if (p % 12 == 0)
            {
                g.setColour (kBorderColour);
                g.fillRect (static_cast<float> (grid.getX()), y + kRowHeight - 1.0f, static_cast<float> (grid.getWidth()), 1.0f);
            }
        }

        // Vertical grid lines
        const double snap = owner.getSnapBeats();
        const double barBeats = seq().getBeatsPerBar();
        const double firstBeat = std::max (0.0, beatForX (static_cast<float> (grid.getX())));
        const double lastBeat = beatForX (static_cast<float> (grid.getRight()));
        const double lineStep = (snap > 0.0 && snap * pxPerBeat >= 6.0) ? snap : 1.0;

        for (double b = std::floor (firstBeat / lineStep) * lineStep; b <= lastBeat; b += lineStep)
        {
            const float x = xForBeat (b);
            const bool isBar = std::abs (std::remainder (b, barBeats)) < 1.0e-6;
            const bool isBeat = std::abs (std::remainder (b, 1.0)) < 1.0e-6;
            g.setColour (isBar ? kBarLine : isBeat ? kBorderColour : kBorderColour.withAlpha (0.45f));
            g.fillRect (x, static_cast<float> (grid.getY()), isBar ? 1.5f : 1.0f, static_cast<float> (grid.getHeight()));
        }

        // Past the loop end
        const float endX = xForBeat (seq().lengthBeats);
        if (endX < grid.getRight())
        {
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillRect (juce::Rectangle<float> (endX, static_cast<float> (grid.getY()),
                                                static_cast<float> (grid.getRight()) - endX, static_cast<float> (grid.getHeight())));
            g.setColour (kAccentColour.withAlpha (0.6f));
            g.fillRect (endX - 1.0f, static_cast<float> (grid.getY()), 2.0f, static_cast<float> (grid.getHeight()));
        }

        // Notes
        const auto& notes = seq().notes;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            const auto r = noteRect (n);
            if (! r.intersects (grid.toFloat()))
                continue;

            const bool isSelected = static_cast<int> (i) == selected;
            const bool outside = n.startBeat >= seq().lengthBeats;
            auto fill = kAccentColour.interpolatedWith (kPanelColour, 0.6f * (1.0f - static_cast<float> (n.velocity)));
            if (outside)
                fill = kTextSecondary.withAlpha (0.35f);
            if (isSelected)
                fill = fill.brighter (0.35f);

            g.setColour (fill);
            g.fillRoundedRectangle (r, 2.5f);
            g.setColour (isSelected ? kTextPrimary : kBgColour.withAlpha (0.7f));
            g.drawRoundedRectangle (r, 2.5f, isSelected ? 1.4f : 1.0f);

            if (r.getWidth() > 30.0f)
            {
                g.setColour (kBgColour.withAlpha (0.85f));
                g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
                g.drawText (juce::MidiMessage::getMidiNoteName (n.pitch, true, true, 4),
                            r.reduced (4.0f, 0.0f), juce::Justification::centredLeft, false);
            }
        }

        // Playhead
        if (playheadBeat >= 0.0)
        {
            g.setColour (kAccentColour);
            g.fillRect (xForBeat (playheadBeat) - 1.0f, static_cast<float> (grid.getY()), 2.0f, static_cast<float> (grid.getHeight()));
        }
    }

    void paintKeys (juce::Graphics& g)
    {
        const auto keys = getKeysArea();
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (keys);

        g.setColour (kHeaderColour);
        g.fillRect (keys);

        for (int p = highPitch; p >= lowPitch; --p)
        {
            const float y = yForPitch (p);
            if (y > keys.getBottom() || y + kRowHeight < keys.getY())
                continue;

            const auto row = juce::Rectangle<float> (static_cast<float> (keys.getX()), y,
                                                     static_cast<float> (keys.getWidth() - 1), static_cast<float> (kRowHeight));
            const bool black = isBlackKey (p);
            const bool held = p == auditionPitch;

            const auto whiteKey = juce::Colour (0xffc9ced6);
            g.setColour (whiteKey);
            g.fillRect (row);
            if (black)
            {
                g.setColour (held ? kAccentColour : juce::Colour (0xff2a2e36));
                g.fillRoundedRectangle (row.withWidth (row.getWidth() * 0.62f).reduced (0.0f, 1.0f), 1.5f);
            }
            else if (held)
            {
                g.setColour (kAccentColour);
                g.fillRect (row);
            }

            // Separators only between adjacent white keys (B|C and E|F).
            if (p % 12 == 0 || p % 12 == 5)
            {
                g.setColour (kBgColour.withAlpha (0.45f));
                g.fillRect (row.getX(), row.getBottom() - 1.0f, row.getWidth(), 1.0f);
            }

            if (p % 12 == 0)
            {
                g.setColour (held ? kTextPrimary : kBgColour);
                g.setFont (juce::FontOptions (9.5f, juce::Font::bold));
                g.drawText (juce::MidiMessage::getMidiNoteName (p, true, true, 4),
                            row.reduced (3.0f, 0.0f), juce::Justification::centredRight, false);
            }
        }

        g.setColour (kBorderColour);
        g.fillRect (keys.getRight() - 1, keys.getY(), 1, keys.getHeight());
    }

    void paintRuler (juce::Graphics& g)
    {
        const auto ruler = getRulerArea();
        g.setColour (kHeaderColour);
        g.fillRect (getLocalBounds().removeFromTop (kRulerHeight));

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (ruler);

        const double barBeats = seq().getBeatsPerBar();
        const int numBars = static_cast<int> (std::ceil (getContentBeats() / barBeats - 1.0e-9));
        g.setFont (juce::FontOptions (11.0f));
        for (int bar = 0; bar < numBars; ++bar)
        {
            const float x = xForBeat (bar * barBeats);
            if (x > ruler.getRight() || x + barBeats * pxPerBeat < ruler.getX())
                continue;

            g.setColour (kBarLine);
            g.fillRect (x, static_cast<float> (ruler.getY() + 6), 1.0f, static_cast<float> (ruler.getHeight() - 6));
            g.setColour (bar * barBeats < seq().lengthBeats ? kTextSecondary : kTextSecondary.withAlpha (0.4f));
            g.drawText (juce::String (bar + 1), juce::Rectangle<float> (x + 4.0f, static_cast<float> (ruler.getY()), 40.0f,
                                                                        static_cast<float> (ruler.getHeight())),
                        juce::Justification::centredLeft, false);
        }

        if (playheadBeat >= 0.0)
        {
            const float x = xForBeat (playheadBeat);
            juce::Path tri;
            tri.addTriangle (x - 5.0f, static_cast<float> (ruler.getY() + 8), x + 5.0f, static_cast<float> (ruler.getY() + 8),
                             x, static_cast<float> (ruler.getBottom()));
            g.setColour (kAccentColour);
            g.fillPath (tri);
        }

        g.setColour (kBorderColour);
        g.fillRect (getLocalBounds().removeFromTop (kRulerHeight).removeFromBottom (1));
    }

    void paintLane (juce::Graphics& g)
    {
        const auto lane = getLaneArea();
        g.setColour (kHeaderColour);
        g.fillRect (getLocalBounds().removeFromBottom (kLaneHeight));

        g.setColour (kTextSecondary);
        g.setFont (juce::FontOptions (10.5f));
        g.drawText ("Vel", getLocalBounds().removeFromBottom (kLaneHeight).removeFromLeft (kKeysWidth).reduced (6, 4),
                    juce::Justification::topLeft, false);

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (lane);

        const auto inner = getLaneInner();
        g.setColour (kBorderColour.withAlpha (0.6f));
        g.fillRect (static_cast<float> (lane.getX()), inner.getY(), static_cast<float> (lane.getWidth()), 1.0f);

        const auto& notes = seq().notes;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            const float x = xForBeat (n.startBeat) + 1.0f;
            if (x < lane.getX() - 4 || x > lane.getRight() + 4)
                continue;

            const float top = inner.getBottom() - static_cast<float> (n.velocity) * inner.getHeight();
            const bool isSelected = static_cast<int> (i) == selected;
            g.setColour (isSelected ? kAccentColour.brighter (0.35f) : kAccentColour.withAlpha (0.65f));
            g.fillRect (x - 1.0f, top, 2.0f, inner.getBottom() - top);
            g.fillEllipse (x - 3.0f, top - 3.0f, 6.0f, 6.0f);
        }
    }

    juce::Rectangle<float> getLaneInner() const
    {
        return getLaneArea().toFloat().reduced (0.0f, 6.0f);
    }

    //==========================================================================
    // Mouse
    int hitTestNote (juce::Point<float> pos) const
    {
        const auto& notes = seq().notes;
        for (int i = static_cast<int> (notes.size()) - 1; i >= 0; --i)
            if (noteRect (notes[static_cast<size_t> (i)]).contains (pos))
                return i;
        return -1;
    }

    bool isOnRightEdge (const NogNote& n, juce::Point<float> pos) const
    {
        const auto r = noteRect (n);
        return pos.x >= r.getRight() - std::min (7.0f, r.getWidth() / 3.0f);
    }

    int findNoteForLane (float x) const
    {
        const auto& notes = seq().notes;
        int best = -1;
        float bestDist = 9.0f;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            float d = std::abs (x - xForBeat (notes[i].startBeat));
            if (static_cast<int> (i) == selected)
                d -= 3.0f;
            if (d < bestDist)
            {
                bestDist = d;
                best = static_cast<int> (i);
            }
        }

        if (best < 0)
        {
            for (size_t i = 0; i < notes.size(); ++i)
            {
                if (x >= xForBeat (notes[i].startBeat) && x <= xForBeat (notes[i].getEndBeat()))
                {
                    best = static_cast<int> (i);
                    if (best == selected)
                        break;
                }
            }
        }
        return best;
    }

    double snapRound (double beat) const
    {
        const double step = owner.getSnapBeats();
        return step > 0.0 ? std::round (beat / step) * step : beat;
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        const auto pos = e.position;
        dragMode = DragMode::none;
        dragChanged = false;
        auto& notes = seq().notes;

        if (getKeysArea().contains (pos.toInt()))
        {
            const int p = pitchForY (pos.y);
            if (p >= lowPitch && p <= highPitch)
            {
                startAudition (p);
                dragMode = DragMode::audition;
            }
            return;
        }

        if (getLaneArea().contains (pos.toInt()))
        {
            const int idx = findNoteForLane (pos.x);
            if (idx >= 0)
            {
                selected = idx;
                dragMode = DragMode::lane;
                setVelocityFromLane (pos.y);
            }
            repaint();
            return;
        }

        if (! getGridArea().contains (pos.toInt()))
            return;

        const int hit = hitTestNote (pos);

        if (e.mods.isPopupMenu())
        {
            if (hit >= 0)
            {
                notes.erase (notes.begin() + hit);
                selected = -1;
                owner.commitEdit();
            }
            repaint();
            return;
        }

        if (hit >= 0)
        {
            selected = hit;
            dragOrig = notes[static_cast<size_t> (hit)];
            if (e.mods.isShiftDown())
            {
                dragMode = DragMode::velocity;
                dragStartY = pos.y;
            }
            else
            {
                dragMode = isOnRightEdge (dragOrig, pos) ? DragMode::resize : DragMode::move;
                dragGrabOffsetBeats = beatForX (pos.x) - dragOrig.startBeat;
                startAudition (dragOrig.pitch);
            }
            repaint();
            return;
        }

        // Empty cell: add a note (dragging then sets its length).
        const int pitch = pitchForY (pos.y);
        if (pitch < lowPitch || pitch > highPitch)
            return;

        const double step = owner.getSnapBeats();
        const double beat = std::max (0.0, beatForX (pos.x));
        const double start = step > 0.0 ? std::floor (beat / step + 1.0e-9) * step : beat;
        const double length = seq().lengthBeats;
        if (start >= length)
            return;

        NogNote n;
        n.pitch = pitch;
        n.startBeat = start;
        n.durationBeats = std::max (NogSequence::kMinDurationBeats, std::min (lastLengthBeats, length - start));
        n.velocity = lastVelocity;
        notes.push_back (n);

        selected = static_cast<int> (notes.size()) - 1;
        dragOrig = n;
        dragMode = DragMode::create;
        dragChanged = true;
        startAudition (pitch);
        owner.updateNameLabel();
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        const auto pos = e.position;

        if (dragMode == DragMode::audition)
        {
            const int p = pitchForY (pos.y);
            if (p != auditionPitch && p >= lowPitch && p <= highPitch)
                startAudition (p);
            return;
        }

        auto& notes = seq().notes;
        if (dragMode == DragMode::none || selected < 0 || selected >= static_cast<int> (notes.size()))
            return;

        auto& n = notes[static_cast<size_t> (selected)];
        const double length = seq().lengthBeats;

        switch (dragMode)
        {
            case DragMode::move:
            {
                double start = snapRound (beatForX (pos.x) - dragGrabOffsetBeats);
                start = juce::jlimit (0.0, std::max (0.0, length - n.durationBeats), start);
                const int pitch = juce::jlimit (lowPitch, highPitch, pitchForY (pos.y));
                if (std::abs (start - n.startBeat) > 1.0e-9 || pitch != n.pitch)
                {
                    n.startBeat = start;
                    n.pitch = pitch;
                    dragChanged = true;
                    if (pitch != auditionPitch)
                        startAudition (pitch);
                }
                break;
            }

            case DragMode::create:
            case DragMode::resize:
            {
                const double step = owner.getSnapBeats();
                const double minDur = step > 0.0 ? step : NogSequence::kMinDurationBeats;
                const double hi = std::max (n.startBeat + NogSequence::kMinDurationBeats, length);
                const double lo = std::min (n.startBeat + minDur, hi);
                const double end = juce::jlimit (lo, hi, snapRound (beatForX (pos.x)));
                if (std::abs ((end - n.startBeat) - n.durationBeats) > 1.0e-9)
                {
                    n.durationBeats = end - n.startBeat;
                    dragChanged = true;
                }
                break;
            }

            case DragMode::velocity:
            {
                n.velocity = juce::jlimit (kMinVelocity, 1.0, dragOrig.velocity + (dragStartY - pos.y) / 120.0);
                dragChanged = true;
                break;
            }

            case DragMode::lane:
                setVelocityFromLane (pos.y);
                break;

            case DragMode::none:
            case DragMode::audition:
                break;
        }

        repaint();
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        stopAudition();

        const auto& notes = seq().notes;
        if (dragChanged && selected >= 0 && selected < static_cast<int> (notes.size()))
        {
            const auto& n = notes[static_cast<size_t> (selected)];
            if (dragMode == DragMode::create || dragMode == DragMode::resize)
                lastLengthBeats = n.durationBeats;
            if (dragMode == DragMode::velocity || dragMode == DragMode::lane)
                lastVelocity = n.velocity;

            owner.commitEdit();
        }

        dragMode = DragMode::none;
        dragChanged = false;
        repaint();
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        auto cursorType = juce::MouseCursor::NormalCursor;
        if (getGridArea().contains (e.position.toInt()))
        {
            const int hit = hitTestNote (e.position);
            if (hit >= 0)
                cursorType = isOnRightEdge (seq().notes[static_cast<size_t> (hit)], e.position)
                             ? juce::MouseCursor::LeftRightResizeCursor
                             : juce::MouseCursor::DraggingHandCursor;
        }
        else if (getLaneArea().contains (e.position.toInt()))
        {
            cursorType = juce::MouseCursor::UpDownResizeCursor;
        }
        setMouseCursor (cursorType);
    }

    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (e.mods.isCommandDown())
        {
            // Horizontal zoom around the mouse position.
            const double anchorBeat = beatForX (e.position.x);
            zoom = juce::jlimit (1.0, 16.0, zoom * std::pow (2.0, static_cast<double> (wheel.deltaY) * 2.0));
            updateMetrics();
            scrollX = anchorBeat * pxPerBeat - (static_cast<double> (e.position.x) - getGridArea().getX());
            clampScroll();
            owner.updateScrollBars();
            repaint();
            return;
        }

        const bool horizontal = e.mods.isShiftDown() || std::abs (wheel.deltaX) > std::abs (wheel.deltaY);
        const float delta = horizontal ? (std::abs (wheel.deltaX) > 0.0f ? wheel.deltaX : wheel.deltaY) : wheel.deltaY;
        const double amount = static_cast<double> (delta) * 240.0 * (wheel.isReversed ? -1.0 : 1.0);

        if (horizontal)
            scrollX -= amount;
        else
            scrollY -= amount;

        clampScroll();
        owner.updateScrollBars();
        repaint();
    }

    bool keyPressed (const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
            return owner.deleteSelectedNote();
        return false; // let musical typing reach the editor
    }

    void focusLost (FocusChangeType) override { stopAudition(); }

    void startAudition (int pitch)
    {
        stopAudition();
        if (pitch < 0 || pitch > 127)
            return;
        auditionPitch = pitch;
        owner.audioProcessor.getKeyboardState().noteOn (1, pitch, static_cast<float> (lastVelocity));
        repaint (getKeysArea());
    }

    void stopAudition()
    {
        if (auditionPitch >= 0)
        {
            owner.audioProcessor.getKeyboardState().noteOff (1, auditionPitch, 0.0f);
            auditionPitch = -1;
            repaint (getKeysArea());
        }
    }

    void setVelocityFromLane (float y)
    {
        auto& notes = seq().notes;
        if (selected < 0 || selected >= static_cast<int> (notes.size()))
            return;

        const auto inner = getLaneInner();
        const double v = juce::jlimit (kMinVelocity, 1.0, 1.0 - static_cast<double> ((y - inner.getY()) / inner.getHeight()));
        auto& n = notes[static_cast<size_t> (selected)];
        if (std::abs (v - n.velocity) > 1.0e-9)
        {
            n.velocity = v;
            dragChanged = true;
        }
    }

    void repaintPlayheadColumn (double beat)
    {
        if (beat < 0.0)
            return;
        const int x = static_cast<int> (std::floor (xForBeat (beat)));
        repaint (x - 6, 0, 12, getHeight() - kLaneHeight);
    }

    enum class DragMode { none, create, move, resize, velocity, lane, audition };

    PianoRollComponent& owner;
    int lowPitch { kDefaultLowPitch };
    int highPitch { kDefaultHighPitch };
    double pxPerBeat { 40.0 };
    double zoom { 1.0 };   // 1 = fit the whole pattern (at least kMinPxPerBeat)
    double scrollX { 0.0 };
    double scrollY { 0.0 };
    double playheadBeat { -1.0 };
    int selected { -1 };
    bool needsCentring { true };

    DragMode dragMode { DragMode::none };
    NogNote dragOrig;
    double dragGrabOffsetBeats { 0.0 };
    float dragStartY { 0.0f };
    bool dragChanged { false };
    int auditionPitch { -1 };
    double lastLengthBeats { 0.25 };
    double lastVelocity { 0.85 };
};

//==============================================================================
PianoRollComponent::PianoRollComponent (NominalGainAudioProcessor& proc)
    : audioProcessor (proc)
{
    for (auto* b : { &newButton, &openButton, &saveButton, &importButton })
        configureButton (*b);

    newButton.onClick = [this] { newPattern(); };
    openButton.onClick = [this] { launchOpenChooser(); };
    saveButton.onClick = [this] { launchSaveChooser(); };
    importButton.onClick = [this] { launchImportChooser(); };

    configureSmallLabel (bpmLabel, "BPM");
    configureSmallLabel (barsLabel, "Bars");
    configureSmallLabel (snapLabel, "Snap");

    configureNumberSlider (bpmSlider, NogSequence::kMinBpm, NogSequence::kMaxBpm, 0.1);
    configureNumberSlider (barsSlider, 1.0, 64.0, 1.0);

    bpmSlider.onValueChange = [this]
    {
        if (isUpdatingControls)
            return;
        audioProcessor.getNogSequence().bpm = bpmSlider.getValue();
        commitEdit();
    };

    barsSlider.onValueChange = [this]
    {
        if (isUpdatingControls)
            return;
        auto& s = audioProcessor.getNogSequence();
        s.lengthBeats = barsSlider.getValue() * s.getBeatsPerBar();
        commitEdit();
    };

    snapBox.addItem ("1/4", 1);
    snapBox.addItem ("1/8", 2);
    snapBox.addItem ("1/16", 3);
    snapBox.addItem ("Off", 4);
    snapBox.setSelectedId (3, juce::dontSendNotification);
    snapBox.setColour (juce::ComboBox::backgroundColourId, kBgColour);
    snapBox.setColour (juce::ComboBox::textColourId, kTextPrimary);
    snapBox.setColour (juce::ComboBox::outlineColourId, kBorderColour);
    snapBox.setWantsKeyboardFocus (false);
    snapBox.onChange = [this] { canvas->repaint(); };
    addAndMakeVisible (snapBox);

    recallPatchToggle.setToggleState (true, juce::dontSendNotification);
    recallPatchToggle.setTooltip ("When opening a .nog, also load its saved synth settings");
    recallPatchToggle.setColour (juce::ToggleButton::textColourId, kTextPrimary);
    recallPatchToggle.setColour (juce::ToggleButton::tickColourId, kAccentColour);
    recallPatchToggle.setColour (juce::ToggleButton::tickDisabledColourId, kTextSecondary);
    recallPatchToggle.setWantsKeyboardFocus (false);
    addAndMakeVisible (recallPatchToggle);

    nameLabel.setColour (juce::Label::textColourId, kTextSecondary);
    nameLabel.setFont (juce::FontOptions (12.0f));
    nameLabel.setJustificationType (juce::Justification::centredRight);
    nameLabel.setMinimumHorizontalScale (0.7f);
    addAndMakeVisible (nameLabel);

    canvas = std::make_unique<NoteCanvas> (*this);
    addAndMakeVisible (*canvas);

    for (auto* sb : { &verticalScroll, &horizontalScroll })
    {
        sb->setAutoHide (false);
        sb->setColour (juce::ScrollBar::thumbColourId, kBorderColour.brighter (0.25f));
        sb->setColour (juce::ScrollBar::trackColourId, kBgColour);
        sb->addListener (this);
        addAndMakeVisible (*sb);
    }

    lastDirectory = juce::File::getCurrentWorkingDirectory();
    refreshFromModel();
}

PianoRollComponent::~PianoRollComponent()
{
    stopTimer();
    verticalScroll.removeListener (this);
    horizontalScroll.removeListener (this);
}

void PianoRollComponent::configureButton (juce::TextButton& button)
{
    button.setColour (juce::TextButton::buttonColourId, kBgColour);
    button.setColour (juce::TextButton::textColourOffId, kTextPrimary);
    button.setWantsKeyboardFocus (false);
    addAndMakeVisible (button);
}

void PianoRollComponent::configureSmallLabel (juce::Label& label, const juce::String& text)
{
    label.setText (text, juce::dontSendNotification);
    label.setColour (juce::Label::textColourId, kTextSecondary);
    label.setFont (juce::FontOptions (12.0f));
    label.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (label);
}

void PianoRollComponent::configureNumberSlider (juce::Slider& slider, double min, double max, double step)
{
    slider.setSliderStyle (juce::Slider::IncDecButtons);
    slider.setIncDecButtonsMode (juce::Slider::incDecButtonsDraggable_Vertical);
    slider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 52, kToolbarHeight);
    slider.setRange (min, max, step);
    slider.setColour (juce::Slider::textBoxTextColourId, kTextPrimary);
    slider.setColour (juce::Slider::textBoxBackgroundColourId, kBgColour);
    slider.setColour (juce::Slider::textBoxOutlineColourId, kBorderColour);
    slider.setColour (juce::TextButton::buttonColourId, kBgColour);
    slider.setColour (juce::TextButton::textColourOffId, kTextPrimary);
    slider.setWantsKeyboardFocus (false);
    addAndMakeVisible (slider);
}

void PianoRollComponent::paint (juce::Graphics& g)
{
    auto panel = getLocalBounds().toFloat();
    g.setColour (kPanelColour);
    g.fillRoundedRectangle (panel, 8.0f);
    g.setColour (kBorderColour);
    g.drawRoundedRectangle (panel.reduced (0.5f), 8.0f, 1.0f);
}

void PianoRollComponent::resized()
{
    auto area = getLocalBounds().reduced (10, 8);

    auto bar = area.removeFromTop (kToolbarHeight);
    auto place = [&bar] (juce::Component& c, int width, int gapAfter = 6)
    {
        c.setBounds (bar.removeFromLeft (width));
        bar.removeFromLeft (gapAfter);
    };

    place (newButton, 52);
    place (openButton, 96);
    place (saveButton, 96);
    place (importButton, 106, 14);
    place (bpmLabel, 34, 4);
    place (bpmSlider, 112, 10);
    place (barsLabel, 36, 4);
    place (barsSlider, 96, 10);
    place (snapLabel, 38, 4);
    place (snapBox, 70, 12);
    place (recallPatchToggle, 112, 8);
    nameLabel.setBounds (bar);

    area.removeFromTop (8);
    horizontalScroll.setBounds (area.removeFromBottom (kScrollBarThickness)
                                    .withTrimmedLeft (NoteCanvas::kKeysWidth)
                                    .withTrimmedRight (kScrollBarThickness + 2));
    area.removeFromBottom (2);
    verticalScroll.setBounds (area.removeFromRight (kScrollBarThickness)
                                  .withTrimmedTop (NoteCanvas::kRulerHeight)
                                  .withTrimmedBottom (NoteCanvas::kLaneHeight + NoteCanvas::kLaneGap));
    area.removeFromRight (2);
    canvas->setBounds (area);

    canvas->updateMetrics();
    if (canvas->needsCentring && canvas->getGridArea().getHeight() > 0)
    {
        canvas->centreOnNotes();
        canvas->needsCentring = false;
    }
    updateScrollBars();
}

void PianoRollComponent::visibilityChanged()
{
    if (isVisible())
    {
        refreshFromModel();
        startTimerHz (30);
    }
    else
    {
        stopTimer();
        canvas->stopAudition();
    }
}

void PianoRollComponent::refreshFromModel()
{
    const auto& s = audioProcessor.getNogSequence();

    isUpdatingControls = true;
    bpmSlider.setValue (s.bpm, juce::dontSendNotification);
    barsSlider.setValue (std::max (1.0, std::ceil (s.lengthBeats / s.getBeatsPerBar() - 1.0e-9)), juce::dontSendNotification);
    isUpdatingControls = false;

    canvas->updateMetrics();
    updateScrollBars();
    updateNameLabel();
    canvas->repaint();
}

void PianoRollComponent::updateScrollBars()
{
    const auto grid = canvas->getGridArea();
    verticalScroll.setRangeLimits (0.0, std::max (canvas->getContentHeight(), static_cast<double> (grid.getHeight())),
                                   juce::dontSendNotification);
    verticalScroll.setCurrentRange (canvas->scrollY, grid.getHeight(), juce::dontSendNotification);
    horizontalScroll.setRangeLimits (0.0, std::max (canvas->getContentWidth(), static_cast<double> (grid.getWidth())),
                                     juce::dontSendNotification);
    horizontalScroll.setCurrentRange (canvas->scrollX, grid.getWidth(), juce::dontSendNotification);
}

void PianoRollComponent::scrollBarMoved (juce::ScrollBar* bar, double newRangeStart)
{
    if (bar == &verticalScroll)
        canvas->scrollY = newRangeStart;
    else
        canvas->scrollX = newRangeStart;
    canvas->clampScroll();
    canvas->repaint();
}

void PianoRollComponent::timerCallback()
{
    const auto& player = audioProcessor.getMidiFilePlayer();
    double beat = -1.0;
    if (audioProcessor.isNogActiveInPlayer())
    {
        const double pos = player.getPositionSeconds();
        if (player.isPlaying() || pos > 0.0)
            beat = audioProcessor.getNogSequence().secondsToBeats (pos);
    }
    canvas->setPlayheadBeat (beat);
}

double PianoRollComponent::getSnapBeats() const
{
    switch (snapBox.getSelectedId())
    {
        case 1: return 1.0;
        case 2: return 0.5;
        case 3: return 0.25;
        default: return 0.0;
    }
}

bool PianoRollComponent::deleteSelectedNote()
{
    auto& notes = audioProcessor.getNogSequence().notes;
    const int sel = canvas->selected;
    if (sel < 0 || sel >= static_cast<int> (notes.size()))
        return false;

    notes.erase (notes.begin() + sel);
    canvas->selected = -1;
    commitEdit();
    return true;
}

void PianoRollComponent::commitEdit()
{
    canvas->updateMetrics();
    updateScrollBars();
    updateNameLabel();
    audioProcessor.pushNogToPlayer (true);
    canvas->repaint();
}

void PianoRollComponent::updateNameLabel()
{
    const auto& s = audioProcessor.getNogSequence();
    nameLabel.setText (audioProcessor.getNogName() + "  |  " + juce::String (static_cast<int> (s.notes.size())) + " notes",
                       juce::dontSendNotification);
}

void PianoRollComponent::replacePattern (NogSequence sequence, const juce::String& name)
{
    audioProcessor.getNogSequence() = std::move (sequence);
    audioProcessor.setNogName (name);
    canvas->selected = -1;
    refreshFromModel();
    canvas->centreOnNotes();
    updateScrollBars();
    audioProcessor.pushNogToPlayer (false);
}

void PianoRollComponent::newPattern()
{
    const auto& current = audioProcessor.getNogSequence();
    NogSequence fresh;
    fresh.bpm = current.bpm;
    fresh.lengthBeats = current.lengthBeats;
    replacePattern (std::move (fresh), "Untitled.nog");
}

void PianoRollComponent::launchOpenChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Open NominalGain pattern", lastDirectory, "*.nog");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file == juce::File())
                                      return;

                                  lastDirectory = file.getParentDirectory();
                                  juce::String error;
                                  auto loaded = NogSequence::loadFromFile (file, &error);
                                  if (! loaded.has_value())
                                  {
                                      if (onStatusMessage)
                                          onStatusMessage (error);
                                      return;
                                  }

                                  if (recallPatchToggle.getToggleState() && loaded->synthParameters.has_value())
                                      audioProcessor.applySynthParameters (*loaded->synthParameters);

                                  replacePattern (std::move (*loaded), file.getFileName());
                              });
}

void PianoRollComponent::launchSaveChooser()
{
    auto name = audioProcessor.getNogName();
    if (! name.endsWithIgnoreCase (".nog"))
        name << ".nog";

    fileChooser = std::make_unique<juce::FileChooser> ("Save NominalGain pattern", lastDirectory.getChildFile (name), "*.nog");
    fileChooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                  | juce::FileBrowserComponent::warnAboutOverwriting,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  auto file = chooser.getResult();
                                  if (file == juce::File())
                                      return;
                                  if (! file.hasFileExtension ("nog"))
                                      file = file.withFileExtension (".nog");

                                  lastDirectory = file.getParentDirectory();

                                  auto& s = audioProcessor.getNogSequence();
                                  s.synthParameters = audioProcessor.getParametersSnapshot(); // always embed the current patch

                                  juce::String error;
                                  if (s.saveToFile (file, &error))
                                  {
                                      audioProcessor.setNogName (file.getFileName());
                                      updateNameLabel();
                                      if (audioProcessor.isNogActiveInPlayer())
                                          audioProcessor.pushNogToPlayer (true); // refresh the player's name
                                      if (onStatusMessage)
                                          onStatusMessage ("Saved " + file.getFileName());
                                  }
                                  else if (onStatusMessage)
                                  {
                                      onStatusMessage (error);
                                  }
                              });
}

void PianoRollComponent::launchImportChooser()
{
    fileChooser = std::make_unique<juce::FileChooser> ("Import MIDI file", lastDirectory, "*.mid;*.midi");
    fileChooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& chooser)
                              {
                                  const auto file = chooser.getResult();
                                  if (file == juce::File())
                                      return;

                                  lastDirectory = file.getParentDirectory();
                                  juce::String error;
                                  auto imported = NogSequence::fromMidiFile (file, 0.0, &error); // keep the file's tempo
                                  if (! imported.has_value())
                                  {
                                      if (onStatusMessage)
                                          onStatusMessage (error.isNotEmpty() ? error : "Could not import " + file.getFileName());
                                      return;
                                  }

                                  replacePattern (std::move (*imported), file.getFileNameWithoutExtension() + ".nog");
                              });
}
