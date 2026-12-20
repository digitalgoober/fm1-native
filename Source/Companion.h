#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>

class FM1Processor;

// The Arturia BeatStep Pro as FM-1 Native's companion. Every instance shares it, and it needs no
// setup: plug it in and the plugin opens it by itself, whatever the host does with it.
//   Sequencer 1 (MIDI channel 1) plays FM-1 A, sequencer 2 (channel 2) plays FM-1 B.
//   In Control mode the top row of knobs (1-8) is FM-1 A's, the bottom row (9-16) FM-1 B's:
//     1-4 = KNOB1-4, 5 = SELECT, 6 = ALGORITHM, 7 = PRESETS, 8 = MASTER.
//   Its clock, PLAY and STOP drive both FM-1s whenever the host's transport isn't running.
// Each instance is FM-1 A or FM-1 B (its "side"); a new instance takes whichever side is free.
class BeatStepPro : private juce::MidiInputCallback, private juce::Timer
{
public:
    BeatStepPro();
    ~BeatStepPro() override;

    void add (FM1Processor*);
    void remove (FM1Processor*);
    int freeSide (const FM1Processor* except = nullptr) const;   // 0 = A, 1 = B

    bool isConnected() const { return connected.load(); }
    static bool isBeatStepPro (const juce::String& deviceName) { return deviceName.containsIgnoreCase ("BeatStep Pro") || deviceName.containsIgnoreCase ("BeatStepPro"); }

    // the BeatStep Pro's factory Control-mode CCs: knobs 1-16
    static constexpr int knobCcs[16] = { 10, 74, 71, 76, 77, 93, 73, 75, 114, 18, 19, 16, 17, 91, 79, 72 };
    // what knob 1-8 of a row does (FwEncoder roles, 7 = MASTER)
    static constexpr int knobTargets[8] = { 3, 4, 5, 6, 0, 1, 2, 7 };
    static constexpr int seqChannel[2] = { 1, 2 };

    // for tests: as if this came from a BeatStep Pro
    void feed (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }

private:
    void timerCallback() override;    // finds the BeatStep Pro when it's plugged in, lets go when it's not
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    juce::CriticalSection lock;
    juce::Array<FM1Processor*> procs;
    std::unique_ptr<juce::MidiInput> input;
    juce::String openId;
    std::atomic<bool> connected { false };
};
