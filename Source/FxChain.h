#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>

// One FM-1's output stage in the app: a DAC model, then a modulation / drive effect, a delay and a
// reverb. Settings are atomics written from the UI and read by the audio thread.
class FxChain
{
public:
    enum Dac { dacClean, dacStudioTape, dacCassette, dacSampler26k, dacSampler40k, dacFmChip, dacMuLaw8, dacAmiga8, dacHandheld4, numDacs };
    enum Mod { modOff, modChorus, modFlanger, modPhaser, modDrive, modCrush, numMods };
    enum Delay { delayOff, delayStereo, delayPingPong, delayTape, numDelays };
    enum Verb { verbOff, verbRoom, verbHall, verbPlate, verbHuge, numVerbs };

    static const char* dacName (int);
    static const char* dacInfo (int);
    static const char* modName (int);
    static const char* delayName (int);
    static const char* verbName (int);
    static const char* divisionName (int);
    static constexpr int numDivisions = 7;

    std::atomic<int> dac { dacClean }, mod { modOff }, delay { delayOff }, verb { verbOff };
    std::atomic<float> modRate { 0.35f }, modDepth { 0.5f }, modMix { 0.5f };   // 0..1
    std::atomic<int> delayDiv { 2 };                                            // 1/8 dotted .. see divisionName
    std::atomic<float> delayFeedback { 0.4f }, delayMix { 0.3f };
    std::atomic<float> verbSize { 0.6f }, verbMix { 0.25f };
    std::atomic<double> bpm { 120.0 };

    void prepare (double rate, int maxBlock);
    void process (float* l, float* r, int n);

    juce::String toString() const;
    void fromString (const juce::String&);

private:
    void processDac (float* l, float* r, int n, int which);
    void processMod (float* l, float* r, int n, int which);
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

    // modulation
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
    float lastSize = -1;
};
