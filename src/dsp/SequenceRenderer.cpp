#include "dsp/SequenceRenderer.h"

#include <algorithm>
#include <cmath>
#include "dsp/SynthEngine.h"

namespace nominalgain::dsp
{

double SequenceRenderer::estimateTailSeconds (const SynthParameters& params) noexcept
{
    const double releaseSec = std::max (0.002, static_cast<double> (params.ampReleaseMs) / 1000.0);

    // Ping-pong delay: repeats until feedback^n falls below -60 dB.
    double delayTail = 0.0;
    if (params.delayEnabled && params.delayMix > 1.0e-5f)
    {
        const double bpm = std::clamp (static_cast<double> (params.tempoBpm), 40.0, 300.0);
        const double delaySec = std::min (2.0, delayDivisionBeats (params.delayDivision) * 60.0 / bpm);
        const double feedback = std::clamp (static_cast<double> (params.delayFeedback), 0.01, 0.85);
        const double repeats = std::log (1.0e-3) / std::log (feedback);
        delayTail = delaySec * (repeats + 1.0);
    }

    double reverbT60 = 0.0;
    if (params.reverbEnabled && params.reverbMix > 1.0e-5f)
    {
        // juce::Reverb (Freeverb) comb feedback = 0.7 + 0.28 * roomSize with ~30 ms comb loops.
        const double feedback = 0.7 + 0.28 * static_cast<double> (std::clamp (params.reverbSize, 0.0f, 1.0f));
        reverbT60 = 0.03 * std::log (1.0e-3) / std::log (feedback);
    }

    // The delay feeds the reverb, so their tails add up.
    return releaseSec + delayTail + reverbT60 + 0.1;
}

void SequenceRenderer::render (const std::vector<TimedMidiEvent>& events,
                               double sequenceEndSeconds,
                               double tailSeconds,
                               double sampleRate,
                               const SynthParameters& params,
                               juce::AudioBuffer<float>& outBuffer)
{
    const double safeSampleRate = sampleRate > 0.0 ? sampleRate : 48000.0;
    const double effectiveTail = tailSeconds >= 0.0 ? tailSeconds : estimateTailSeconds (params);

    double lastEventSec = std::max (0.0, sequenceEndSeconds);
    for (const auto& evt : events)
        lastEventSec = std::max (lastEventSec, evt.timeSeconds);

    const double totalSeconds = std::max (0.05, lastEventSec + effectiveTail);
    const int totalSamples = std::max (1, static_cast<int> (std::ceil (totalSeconds * safeSampleRate)));
    constexpr int blockSize = 512;

    SynthEngine engine;
    engine.setParameters (params);
    engine.prepare (safeSampleRate, blockSize);

    outBuffer.setSize (2, totalSamples, false, true, false);
    outBuffer.clear();

    juce::AudioBuffer<float> blockBuffer (2, blockSize);
    juce::MidiBuffer blockMidi;

    std::vector<const TimedMidiEvent*> sortedEvents;
    sortedEvents.reserve (events.size());
    for (const auto& evt : events)
        sortedEvents.push_back (&evt);

    std::stable_sort (sortedEvents.begin(), sortedEvents.end(),
                      [] (const TimedMidiEvent* a, const TimedMidiEvent* b)
                      {
                          return a->timeSeconds < b->timeSeconds;
                      });

    size_t eventIndex = 0;
    for (int sampleOffset = 0; sampleOffset < totalSamples; sampleOffset += blockSize)
    {
        const int numSamples = std::min (blockSize, totalSamples - sampleOffset);
        blockBuffer.setSize (2, numSamples, false, false, true);
        blockMidi.clear();

        while (eventIndex < sortedEvents.size())
        {
            const auto* evt = sortedEvents[eventIndex];
            const int eventSample = static_cast<int> (std::llround (evt->timeSeconds * safeSampleRate));
            if (eventSample >= sampleOffset + numSamples)
                break;

            const int localSample = juce::jlimit (0, numSamples - 1, eventSample - sampleOffset);
            blockMidi.addEvent (evt->message, localSample);
            ++eventIndex;
        }

        engine.process (blockBuffer, blockMidi);

        for (int ch = 0; ch < 2; ++ch)
            outBuffer.copyFrom (ch, sampleOffset, blockBuffer, ch, 0, numSamples);
    }
}

} // namespace nominalgain::dsp
