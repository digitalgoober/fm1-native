#include "Companion.h"
#include "PluginProcessor.h"

BeatStepPro::BeatStepPro()
{
    timerCallback();
    startTimer (2000);
}

BeatStepPro::~BeatStepPro()
{
    stopTimer();
    if (input != nullptr) input->stop();
    input.reset();
}

void BeatStepPro::add (FM1Processor* p)
{
    const juce::ScopedLock sl (lock);
    procs.addIfNotAlreadyThere (p);
}

void BeatStepPro::remove (FM1Processor* p)
{
    const juce::ScopedLock sl (lock);
    procs.removeFirstMatchingValue (p);
}

int BeatStepPro::freeSide (const FM1Processor* except) const
{
    const juce::ScopedLock sl (lock);
    bool used[2] {};
    for (auto* p : procs)
        if (p != except)
            used[juce::jlimit (0, 1, p->getSide())] = true;
    return used[0] && ! used[1] ? 1 : 0;
}

void BeatStepPro::timerCallback()
{
    juce::MidiDeviceInfo found;
    for (auto& d : juce::MidiInput::getAvailableDevices())
        if (isBeatStepPro (d.name)) { found = d; break; }

    if (found.identifier.isEmpty())
    {
        if (input != nullptr) { input->stop(); input.reset(); openId = {}; }
        connected.store (false);
        return;
    }
    if (input != nullptr && openId == found.identifier) return;
    if (input != nullptr) { input->stop(); input.reset(); }
    input = juce::MidiInput::openDevice (found.identifier, this);
    if (input != nullptr) { openId = found.identifier; input->start(); }
    connected.store (input != nullptr);
}

void BeatStepPro::handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m)
{
    const auto* d = m.getRawData();
    const int n = m.getRawDataSize();
    if (n < 1 || n > 3) return;
    const uint8_t s = d[0], a = n > 1 ? d[1] : 0, b = n > 2 ? d[2] : 0;
    const juce::ScopedLock sl (lock);

    // clock and transport: both FM-1s
    if (s == 0xF8 || s == 0xFA || s == 0xFB || s == 0xFC)
    {
        for (auto* p : procs) p->companionMidi (s, 0, 0);
        return;
    }
    if (s >= 0xF0) return;

    // Control-mode knobs: the top row is A's, the bottom row B's, on whatever channel they send
    if ((s & 0xF0) == 0xB0)
        for (int k = 0; k < 16; ++k)
            if (knobCcs[k] == a)
            {
                for (auto* p : procs)
                    if (p->getSide() == k / 8)
                        p->companionKnob (knobTargets[k % 8], b);
                return;
            }

    // sequencer 1 plays A, sequencer 2 plays B (the drum sequencer is left to the host)
    const int ch = (s & 0x0F) + 1;
    for (int side = 0; side < 2; ++side)
        if (ch == seqChannel[side])
            for (auto* p : procs)
                if (p->getSide() == side)
                    p->companionMidi (s, a, b);
}
