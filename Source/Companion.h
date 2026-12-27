#pragma once
#include <juce_audio_devices/juce_audio_devices.h>
#include <atomic>
#include <array>

class FM1Processor;

// The Arturia BeatStep Pro as FM-1 Native's companion. Every instance shares it, and it needs no
// setup: plug it in and the plugin opens it by itself, whatever the host does with it.
//   Sequencer 1 (MIDI channel 1) plays FM-1 A, sequencer 2 (channel 2) plays FM-1 B, on their keys.
//   In Control mode the top row of knobs (1-8) is FM-1 A's, the bottom row (9-16) FM-1 B's:
//     1-4 = KNOB1-4, 5 = SELECT, 6 = ALGORITHM, 7 = PRESETS, 8 = MASTER.
//   Its pads (and drum sequencer) on any other channel are a keyboard on one FM-1's keys (A until
//   another instance takes them): the bottom row (notes 36-43) C D E F G A B C from C4, the top row
//   (44-51) the sharps.
//   With an FM-1 C they can play C instead (the default with three), as a drum machine: a key per pad.
//   Its clock, PLAY and STOP drive every FM-1 whenever the host's transport isn't running.
// Each instance is FM-1 A, B or C (its "side"); a new instance takes whichever side is free.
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

    // the CCs its knobs 1-16 send (Control mode) and how: absolute 0..127, or relative (centred on 64,
    // or two's complement). Arturia's factory CCs until it's taught (`teach`), which is kept for good.
    static constexpr int factoryCcs[16] = { 10, 74, 71, 76, 77, 93, 73, 75, 114, 18, 19, 16, 17, 91, 79, 72 };
    enum KnobMode { absolute = 0, relative64 = 1, relativeTwos = 2 };
    int getKnobCc (int k) const { return knobCc[(size_t) k].load(); }
    void teach();                  // the next 16 knobs turned, in order, are knobs 1-16
    void cancelTeach() { teachStep.store (-1); }
    int getTeachStep() const { return teachStep.load(); }   // -1: not teaching, else the knob to turn next (0..15)
    void resetKnobs();             // back to the factory CCs
    uint32_t getLastMessage() const { return lastMessage.load(); }   // status << 16 | data1 << 8 | data2
    // its clock: the tempo it sends (0: no clock lately) and whether its transport runs
    double getBpm() const;
    bool isRunning() const { return running.load(); }
    long long getClockTicks() const { return clockTicks.load(); }   // 24 a beat since its last PLAY
    // the pads are a little keyboard on the FM-1's own keys (every firmware plays those): the bottom
    // row C D E F G A B C from C4, the top row the sharps above them (-1: no key, between E-F and B-C)
    static constexpr int padKeys[16] = { 7, 9, 11, 12, 14, 16, 18, 19,  8, 10, -1, 13, 15, 17, -1, 20 };
    // the pads' side can also be 2, FM-1 C, the drum machine: one key per pad in a row, C4 to D#5
    static constexpr int drumKeys[16] = { 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22 };
    static constexpr int drumChannel = 10;
    int getPadSide() const { return padSide.load(); }   // kept for old saves: the drums now always go to C when there is one
    void setPadSide (int s) { padSide.store (s); }
    // what knob 1-8 of a row does (FwEncoder roles, 7 = MASTER)
    static constexpr int knobTargets[8] = { 3, 4, 5, 6, 0, 1, 2, 7 };
    static constexpr int seqChannel[2] = { 1, 2 };

    // for tests: as if this came from a BeatStep Pro
    void feed (const juce::MidiMessage& m) { handleIncomingMidiMessage (nullptr, m); }

private:
    void timerCallback() override;    // finds the BeatStep Pro when it's plugged in, lets go when it's not
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage&) override;

    void loadKnobs();
    void saveKnobs();
    void learnKnob (uint8_t cc, uint8_t value);

    std::array<std::atomic<int>, 16> knobCc {}, knobMode {};
    std::atomic<int> teachStep { -1 };
    int teachCc = -1, teachCount = 0;
    uint8_t teachValues[8] {};
    std::atomic<uint32_t> lastMessage { 0 };
    std::atomic<double> bpm { 0.0 }, lastTick { 0.0 };
    std::atomic<bool> running { false };
    std::atomic<long long> clockTicks { 0 };
    std::atomic<int> padSide { 0 };   // which FM-1 the pads play
    double tickStart = 0.0;
    int ticks = 0;
    juce::CriticalSection lock;
    juce::Array<FM1Processor*> procs;
    std::unique_ptr<juce::MidiInput> input;
    juce::String openId;
    std::atomic<bool> connected { false };
};
