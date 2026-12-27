#include "Companion.h"
#include "PluginProcessor.h"
#include "Library.h"

BeatStepPro::BeatStepPro()
{
    loadKnobs();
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
    bool used[3] {};
    for (auto* p : procs)
        if (p != except)
            used[juce::jlimit (0, 2, p->getSide())] = true;
    for (int s = 0; s < 3; ++s)
        if (! used[s]) return s;
    return 0;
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
        const double now = juce::Time::getMillisecondCounterHiRes();
        if (s == 0xF8)
        {
            // the tempo over the last 24 ticks (a beat)
            if (ticks == 0 || now - lastTick.load() > 1000.0) { tickStart = now; ticks = 0; }
            if (++ticks > 24)
            {
                // the tempo it sends, held steady: MIDI arrives with jitter (more when the computer is busy),
                // and delays and slicers that follow a wobbling tempo glitch
                const double raw = 60000.0 / (now - tickStart) * (ticks - 1) / 24.0;
                const double prev = bpm.load();
                const double next = prev <= 0.0 || std::abs (raw - prev) > 8.0 ? raw : prev + (raw - prev) * 0.3;
                if (prev <= 0.0 || std::abs (next - prev) >= 0.2) bpm.store (std::round (next * 10.0) / 10.0);
                tickStart = now; ticks = 1;
            }
            lastTick.store (now);
            if (running.load()) clockTicks.fetch_add (1);
        }
        else
        {
            if (s == 0xFA) clockTicks.store (0);
            running.store (s != 0xFC);
        }
        for (auto* p : procs) p->companionMidi (s, 0, 0);
        return;
    }
    if (s >= 0xF0) return;

    lastMessage.store ((uint32_t) s << 16 | (uint32_t) a << 8 | b);

    // Control-mode knobs: the top row is A's, the bottom row B's, on whatever channel they send
    if ((s & 0xF0) == 0xB0)
    {
        if (teachStep.load() >= 0) { learnKnob (a, b); return; }
        for (int k = 0; k < 16; ++k)
            if (knobCc[(size_t) k].load() == a)
            {
                const int mode = knobMode[(size_t) k].load();
                const int delta = mode == relative64 ? (int) b - 64 : mode == relativeTwos ? (b < 64 ? (int) b : (int) b - 128) : 0;
                for (auto* p : procs)
                    if (p->getSide() == k / 8)
                    {
                        if (mode == absolute) p->companionKnob (knobTargets[k % 8], b);
                        else if (delta != 0) p->companionTurn (knobTargets[k % 8], delta);
                    }
                return;
            }
    }

    // sequencer 1 plays A, sequencer 2 plays B
    const int ch = (s & 0x0F) + 1;
    for (int side = 0; side < 2; ++side)
        if (ch == seqChannel[side])
        {
            // its notes press the FM-1's keys (every firmware plays those, not every one reads MIDI),
            // an octave up or down into F3-G5 when outside; anything else goes on as MIDI
            const int kind = s & 0xF0;
            for (auto* p : procs)
                if (p->getSide() == side)
                {
                    if (kind == 0x90 || kind == 0x80)
                    {
                        int k = (int) a - 53;
                        while (k < 0) k += 12;
                        while (k > 26) k -= 12;
                        p->companionKey (k, kind == 0x90 && b > 0);
                    }
                    else p->companionMidi (s, a, b);
                }
            return;
        }

    // the pads (and the drum sequencer that plays them), on any other channel (the drum track's is 10)
    const int kind = s & 0xF0;
    if (kind == 0x90 || kind == 0x80)
    {
        const int pad = a < 36 ? (int) a % 16 : (a - 36) % 16;    // 0-7 bottom row, 8-15 top row
        const bool down = kind == 0x90 && b > 0;
        // the drums are FM-1 C's, as sequencer 1 is A's and 2 is B's; with no C they're a little
        // keyboard on A
        bool hasC = false;
        for (auto* p : procs) hasC = hasC || p->getSide() == 2;
        const int target = hasC ? 2 : 0;
        if (target == 2)
        {
            // FM-1 C as the drum machine: each of the 16 pads its own key, C4 up to D#5, so a drum
            // firmware gets 16 different sounds
            for (auto* p : procs)
                if (p->getSide() == 2)
                    p->companionKey (drumKeys[pad], down);
        }
        else if (padKeys[pad] >= 0)
        {
            // the little keyboard on A or B: the bottom row C to C, the top row the sharps
            for (auto* p : procs)
                if (p->getSide() == target)
                    p->companionKey (padKeys[pad], down);
        }
    }
}

//==============================================================================
// Teaching: knob 1's CC is the first CC that arrives, knob 2's the next different one, and so on; how
// it sends (absolute or relative) is told by its first few values
void BeatStepPro::teach()
{
    teachCc = -1;
    teachCount = 0;
    teachStep.store (0);
}

void BeatStepPro::learnKnob (uint8_t cc, uint8_t value)
{
    const int step = teachStep.load();
    if (step < 0) return;
    if ((int) cc != teachCc)
    {
        // the knob before this one is done
        for (int k = 0; k < step; ++k)
            if (knobCc[(size_t) k].load() == cc) return;    // one already taught: ignore it
        if (teachCc >= 0) { teachStep.store (step + 1); if (step + 1 >= 16) { teachStep.store (-1); saveKnobs(); return; } }
        teachCc = cc;
        teachCount = 0;
        knobCc[(size_t) teachStep.load()].store (cc);
    }
    if (teachCount < 8) teachValues[teachCount++] = value;
    bool near64 = true, small = true;
    for (int i = 0; i < teachCount; ++i)
    {
        near64 = near64 && teachValues[i] >= 56 && teachValues[i] <= 72 && teachValues[i] != 64;
        small = small && (teachValues[i] <= 15 || teachValues[i] >= 113) && teachValues[i] != 0;
    }
    knobMode[(size_t) teachStep.load()].store (teachCount >= 3 && near64 ? relative64 : teachCount >= 3 && small ? relativeTwos : absolute);
    if (teachStep.load() == 15 && teachCount >= 3) { teachStep.store (-1); saveKnobs(); }
}

void BeatStepPro::resetKnobs()
{
    teachStep.store (-1);
    for (int k = 0; k < 16; ++k) { knobCc[(size_t) k].store (factoryCcs[k]); knobMode[(size_t) k].store (absolute); }
    // (after any save still on its way)
    juce::MessageManager::callAsync ([] { Paths::root().getChildFile ("beatstep.json").deleteFile(); });
}

void BeatStepPro::loadKnobs()
{
    for (int k = 0; k < 16; ++k) { knobCc[(size_t) k].store (factoryCcs[k]); knobMode[(size_t) k].store (absolute); }
    auto v = juce::JSON::parse (Paths::root().getChildFile ("beatstep.json"));
    if (auto* ccs = v["knobs"].getArray(); ccs != nullptr && ccs->size() == 16)
        for (int k = 0; k < 16; ++k) knobCc[(size_t) k].store ((int) (*ccs)[k]);
    if (auto* modes = v["modes"].getArray(); modes != nullptr && modes->size() == 16)
        for (int k = 0; k < 16; ++k) knobMode[(size_t) k].store ((int) (*modes)[k]);
}

void BeatStepPro::saveKnobs()
{
    juce::Array<juce::var> ccs, modes;
    for (int k = 0; k < 16; ++k) { ccs.add (knobCc[(size_t) k].load()); modes.add (knobMode[(size_t) k].load()); }
    auto* o = new juce::DynamicObject();
    o->setProperty ("knobs", ccs);
    o->setProperty ("modes", modes);
    juce::var v (o);
    juce::MessageManager::callAsync ([v] { Paths::root().getChildFile ("beatstep.json").replaceWithText (juce::JSON::toString (v)); });
}

double BeatStepPro::getBpm() const
{
    return juce::Time::getMillisecondCounterHiRes() - lastTick.load() < 1000.0 ? bpm.load() : 0.0;
}
