#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

// One FM-1's output stage in the app: a DAC model, then a stack of effects you punch in and out, always
// in this order: FILTER (a DJ sweep), DRIVE, CRUSH, MFX (one of several), DELAY, VERB. Each effect has
// three CTRL values (0..1) whose meaning depends on it, and some a TYPE. Settings are atomics written
// from the UI and read by the audio thread.
class FxChain
{
public:
    enum Dac { dacClean, dacStudioTape, dacCassette, dacSampler26k, dacSampler40k, dacFmChip, dacMuLaw8, dacAmiga8, dacHandheld4, numDacs };
    enum Slot { slotFilter, slotDrive, slotCrush, slotMfx, slotDelay, slotVerb, numSlots };
    enum Mfx { mfxChorus, mfxFlanger, mfxPhaser, mfxRing, mfxSlicer, mfxAutoPan, mfxResonator, mfxIsolator, mfxStutter, numMfx };
    enum DelayType { delayStereo, delayPingPong, delayTape, numDelayTypes };
    enum VerbType { verbRoom, verbHall, verbPlate, verbHuge, numVerbTypes };

    static const char* dacName (int);
    static const char* dacInfo (int);
    static const char* slotName (int slot);
    static int numTypes (int slot);                          // 0: no TYPE
    static const char* typeName (int slot, int type);
    static const char* ctrlName (int slot, int type, int k); // k 0..2
    static juce::String ctrlValue (int slot, int type, int k, float v);   // as shown while turning
    static const char* divisionName (int);
    static constexpr int numDivisions = 7;

    std::atomic<int> dac { dacClean };
    std::atomic<bool> on[numSlots] {};
    std::atomic<int> type[numSlots] {};
    std::atomic<float> ctrl[numSlots][3];
    std::atomic<double> bpm { 120.0 };

    FxChain();
    void resetSlot (int slot);       // its CTRL values back to where they start
    static float defaultCtrl (int slot, int type, int k);

    void prepare (double rate, int maxBlock);
    void process (float* l, float* r, int n);

    juce::String toString() const;
    void fromString (const juce::String&);

private:
    void processDac (float* l, float* r, int n, int which);
    void processFilter (float* l, float* r, int n);
    void processDrive (float* l, float* r, int n);
    void processCrush (float* l, float* r, int n);
    void processMfx (float* l, float* r, int n, int which);
    void processDelay (float* l, float* r, int n, int which);
    void processVerb (float* l, float* r, int n, int which);

    double sr = 48000;
    juce::Random rng;

    // DAC: sample and hold, filters, tape wobble
    double holdPhase = 0;
    float held[2] {};
    juce::IIRFilter post[2][2], bump[2];
    std::vector<float> wobble[2];
    int wobbleW = 0;
    double wowPh = 0, flutPh = 0;
    int lastDac = -1;

    // filter, drive
    juce::dsp::StateVariableTPTFilter<float> svf;
    int svfMode = -1;
    double filterLfo = 0;
    float driveTone[2] {};
    // modulation
    double ringPh = 0, slicePh = 0, panPh = 0;
    std::vector<float> comb[2];
    int combW = 0;
    juce::IIRFilter isoLow[2], isoHigh[2];
    float isoLowCut = -1;
    std::vector<float> loop[2];                  // stutter: a slice caught on the beat, repeated
    int loopLen = 0, loopPos = 0, loopFill = 0;
    double lastBeat = -1;
    int lastMfx = -1;
    juce::dsp::Chorus<float> chorus;
    juce::dsp::Phaser<float> phaser;
    std::vector<float> dry[2];
    float crushHold[2] {};
    double crushPhase = 0;

    // delay
    std::vector<float> line[2];
    int lineW = 0;
    float smoothedTime = -1;
    juce::IIRFilter tapeLp[2], tapeHp[2];
    double echoPh = 0;

    // reverb
    juce::Reverb reverb;
    int lastVerb = -1;
    float lastSize = -1, lastTone = -1;
};
