#pragma once
#include <juce_core/juce_core.h>
#include <atomic>

// GEN: four generative voices that play the FM-1s (or a MIDI output) by themselves, in time with the
// app's shared clock. Each voice is one of four kinds, each drawn on a 16 x 8 grid you can click:
//   EUCLID  eight lanes, each with its hits spread evenly over the length (a drum machine that writes itself)
//   SHIFT   a looping 16-step melody that rewrites some of its steps as it goes, or stays locked
//   LIFE    cells that live and die (Conway's rules); the playhead sweeps the columns and live cells play
//   ARP     a chord arpeggiated with a chance per step, whose root drifts through the key
// Settings are atomics written by the UI; the audio thread reads them and plays. The grid's cells are
// shared too: the UI draws and edits them, and LIFE and SHIFT rewrite them as they play.
class Generative
{
public:
    static constexpr int cols = 16, rows = 8, numVoices = 4, numParams = 4;
    enum Kind { kindEuclid, kindShift, kindLife, kindArp, numKinds };
    enum Target { toA, toB, toC, toMidi, numTargets };
    static constexpr int numRates = 6, numScales = 11, numOctaves = 6;

    static const char* kindName (int);
    static const char* targetName (int);
    static const char* rateName (int);
    static const char* scaleName (int);
    static const char* noteName (int);                       // C .. B
    static const char* paramName (int kind, int k);
    static juce::String paramValue (int kind, int k, float v);
    static float defaultParam (int kind, int k);
    static double stepsPerBeat (int rate);

    struct Voice
    {
        std::atomic<bool> on { false };
        std::atomic<int> kind { kindEuclid }, target { toA }, channel { 1 }, rate { 3 }, octave { 3 };   // octave 3 = C4
        std::atomic<float> param[numParams];
        std::atomic<float> gate { 0.5f }, velocity { 0.8f };
        // what each kind draws and plays from (cells 0..8; row 0 is the bottom row):
        // EUCLID cell[r][0] = lane r's hits; SHIFT cell[0][c] = step c's row + 1 (0 a rest);
        // LIFE cell[r][c] = alive; ARP cell[0][c] = step c's chance in eighths
        std::atomic<uint8_t> cell[rows][cols];
        // to the UI: the step playing now and the rows that sounded on it
        std::atomic<int> shownStep { -1 };
        std::atomic<uint32_t> shownRows { 0 };
        std::atomic<int> generation { 0 };

        // the audio thread's own
        long long lastStep = -1;
        int lastRate = -1;
        double lastRatio = 1.0;
        int arpIndex = 0, arpRoot = 0, arpDir = 1, stale = 0;
        uint32_t lastLife = 0;
    };

    Generative();

    std::atomic<int> root { 0 }, scale { 0 };     // the key every voice plays in
    juce::String presetName;                      // the UI's: the preset this came from ("" none)
    Voice voice[numVoices];

    void setKind (int v, int kind);    // a new kind: its own starting pattern and settings
    void clear (int v);
    void randomise (int v);
    void cellClicked (int v, int row, int col);   // the grid, as each kind reads a click
    int euclidHit (int v, int lane, int step) const;   // 1 when lane plays on step (for drawing)
    int length (int v) const;          // how many columns the voice loops over

    // the notes it plays: a target (Target), a channel (1..16) and a MIDI message at a sample
    struct Event { int target, channel, pos; uint8_t s, a, b; };
    static constexpr int maxEvents = 512;

    // n samples from beat position beat at bpm; restart: the clock started again from the top.
    // channelOf[t]: the channel each FM-1 listens on; ratioOf[t] (or null): each FM-1's clock against
    // the shared one, for polyrhythms (a voice runs at its target's). Returns how many events it wrote.
    int process (double beat, double bpm, bool running, bool restart, int n, double rate, const int* channelOf, Event* out,
                 const double* ratioOf = nullptr);
    int allOff (Event* out);    // ends every sounding note

    // the FM-1's drum keys, for C as a drum machine (EUCLID lanes on C play these)
    static int drumNote (int lane);

    juce::String toString() const;
    void fromString (const juce::String&);

    // the pure parts, for tests
    static bool euclid (int pulses, int steps, int step);
    static uint8_t lifeNext (const uint8_t (&g)[rows][cols], int r, int c);
    int degreeToNote (int degree, int octave) const;

private:
    void stepVoice (int v, long long step, int pos, double stepSamples, const int* channelOf, Event* out, int& ne);
    void note (int v, int noteNum, int vel, int pos, double length, const int* channelOf, Event* out, int& ne);
    void lifeGenerate (Voice&);

    struct Held { int target, channel, note; double left; };
    static constexpr int maxHeld = 64;
    Held held[numVoices][maxHeld] {};
    int numHeld[numVoices] {};
    juce::Random rng;
    bool wasRunning = false;
};
