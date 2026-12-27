#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <array>
#include <vector>

// The FM-1 Native app's 4-track: a tape recorder of four stereo tracks, each recording FM-1 A, B or
// both, with overdubs (arm a track, record, the others play back), a channel strip per track (3-band
// EQ, pan, volume, mute, solo), and a bounce of the mix (and of each track) to WAV. Tracks are 16-bit in memory, in chunks the message
// thread allocates ahead of the audio thread.
class FourTrack
{
public:
    static constexpr int numTracks = 5;
    static constexpr int inputTrack = 4;               // channel 5: the audio interface's inputs only
    static constexpr int chunkFrames = 1 << 16;        // ~1.4 s at 48 kHz
    static constexpr int maxChunks = 1024;             // ~23 minutes a track at 48 kHz
    static constexpr int overviewFrames = 2048;        // one peak per this many frames, for the panel
    enum Source { fromA = 0, fromB = 1, fromBoth = 2, fromC = 3, fromIn1 = 4, fromIn2 = 5 };   // fromBoth: every FM-1 that runs, summed

    FourTrack();
    ~FourTrack();

    // the audio thread: what the FM-1s play now (stereo each) in, the tape's playback added to out
    void prepare (double sampleRate);
    // ins: the interface's inputs (numIns of them), for channel 5
    void process (const float* const* a, const float* const* b, const float* const* c, const float* const* ins, int numIns, float* const* out, int numOut, int n);
    std::atomic<int> inputLatency { 0 };      // frames: channel 5's recordings are moved back by this, to line up with what you heard
    std::atomic<bool> monitorInput { false }; // hear the interface's inputs through channel 5 (off: a mic can't feed back)

    // the transport (message thread)
    void play();
    void record();
    void stop();                 // at once (for loads, flips, saves)
    void stopWithWindDown();     // the STOP key: the motor winds down, pitch falling, as a real deck's does
    std::atomic<bool> motor { true };    // the motor's inertia: spin-up on PLAY, wind-down on STOP (off in tests)
    bool busy() const { return playing.load() || winding.load(); }
    void rewind();
    void locate (juce::int64 frame) { position.store (juce::jmax ((juce::int64) 0, frame)); }
    // the master as the panel draws it: per column of [from, to), the loudest of the audible tracks
    // summed at their levels (0..~1), from the overview peaks
    void masterOverview (juce::int64 from, juce::int64 to, int cols, std::vector<float>& out) const;
    bool isPlaying() const   { return playing.load(); }
    bool isRecording() const { return recording.load(); }
    double getSeconds() const { return (double) position.load() / rate.load(); }
    juce::int64 getPosition() const { return position.load(); }
    juce::int64 getLongest() const;
    double getRate() const { return rate.load(); }

    // tracks (message thread)
    void setArmed (int t, bool on)    { tracks[(size_t) t].armed.store (on); }
    bool isArmed (int t) const        { return tracks[(size_t) t].armed.load(); }
    void setMuted (int t, bool on)    { tracks[(size_t) t].muted.store (on); }
    bool isMuted (int t) const        { return tracks[(size_t) t].muted.load(); }
    void setSource (int t, int s)     { tracks[(size_t) t].source.store (s); }
    int getSource (int t) const       { return tracks[(size_t) t].source.load(); }
    // how a track takes its source: stereo, mono (L + R summed), or one side of a stereo pair
    enum Mode { stereo = 0, mono = 1, leftOnly = 2, rightOnly = 3 };
    void setMode (int t, int m)       { tracks[(size_t) t].mode.store (m); }
    int getMode (int t) const         { return tracks[(size_t) t].mode.load(); }
    void setTrim (int t, float db)    { tracks[(size_t) t].trim.store (juce::Decibels::decibelsToGain (db)); tracks[(size_t) t].trimDb.store (db); }
    float getTrim (int t) const       { return tracks[(size_t) t].trimDb.load(); }    // dB, on the way in
    void setLevel (int t, float v)    { tracks[(size_t) t].level.store (v); }
    float getLevel (int t) const      { return tracks[(size_t) t].level.load(); }
    juce::int64 getLength (int t) const { return tracks[(size_t) t].length.load(); }
    void setSoloed (int t, bool on)   { tracks[(size_t) t].solo.store (on); }
    bool isSoloed (int t) const       { return tracks[(size_t) t].solo.load(); }
    void setPan (int t, float p)      { tracks[(size_t) t].pan.store (p); }           // -1 left .. 1 right
    float getPan (int t) const        { return tracks[(size_t) t].pan.load(); }
    enum Band { low = 0, mid = 1, high = 2 };                                       // 200 Hz shelf, 1.2 kHz bell, 5 kHz shelf
    void setEq (int t, int band, float db) { tracks[(size_t) t].eq[(size_t) band].store (db); tracks[(size_t) t].eqChanged.store (true); }
    float getEq (int t, int band) const    { return tracks[(size_t) t].eq[(size_t) band].load(); }
    float takePeak (int t)            { return tracks[(size_t) t].peak.exchange (0.0f); }
    uint8_t overview (int t, int i) const { return i >= 0 && i < (int) tracks[(size_t) t].view.size() ? tracks[(size_t) t].view[(size_t) i].load() : 0; }
    bool clearTrack (int t);          // only while stopped
    void maintain();                  // message thread, often: keeps chunks ready for recording
    bool isFull() const { return full.load(); }

    // the click: heard while the tape runs (never recorded or bounced), beat 1 of 4 accented;
    // with count-in, REC first counts one bar of clicks before the tape rolls
    std::atomic<bool> clickOn { false }, countIn { true };
    std::atomic<double> clickBpm { 120.0 };
    std::atomic<float> clickLevel { 0.5f };
    // the tape's own character on playback (and in the bounce): wow, flutter and hiss, 0..1
    std::atomic<float> wow { 0.2f }, flutter { 0.2f }, hiss { 0.1f }, pitch { 0.0f }, saturation { 0.0f };   // pitch in semitones -12..12, saturation 0..1
    // SPEED (varispeed): the tape itself runs faster or slower, so pitch and tempo move together, in
    // semitones -12..12 (x0.5 .. x2). It acts on recording too, as on a real deck: a part recorded slow
    // plays back faster and higher at normal speed. The counter and the click follow the tape.
    std::atomic<float> speed { 0.0f };
    static double speedRatio (float semitones) { return std::pow (2.0, juce::jlimit (-12.0f, 12.0f, semitones) / 12.0); }
    // master limiter: a push button on the master section, on everything you hear and on the bounce
    std::atomic<bool> limiterOn { false };
    std::atomic<float> limiterReduction { 0.0f };   // dB of gain reduction, for the GR lamp
    void limitMaster (float* const* out, int numOut, int n) { if (limiterOn.load()) masterLimiter.process (out, numOut, n, sampleRateOrDefault(), &limiterReduction); else limiterReduction = 0; }
    std::atomic<float> outPeak[2] { {0.0f}, {0.0f} };   // the app's output, for the master meter (the app's mixer writes it)
    int countInBeat() const { const int b = countInLeft.load(); return b > 0 ? 4 - (int) ((b - 1) / juce::jmax (1.0, framesPerBeat())) : 0; }

    // the mix of the four tracks (mutes and levels as set) to a 24-bit WAV, and with stems each track
    // to one of its own beside it; only while stopped (the caller runs it off the message thread)
    bool bounce (const juce::File& mix, bool stems, juce::String& error);

    // tapes as project files: Tapes / <tape> / the .fm1tape file (the caller's metadata: title, the
    // mixer, as XML), "Tracks 1-4" / Track N.wav (16-bit stereo) for each recorded track, and
    // "Misc. Project Recordings" for the takes library; only while stopped
    static constexpr const char* tracksFolderName = "Tracks 1-4";
    static constexpr const char* miscFolderName = "Misc. Project Recordings";
    void newTape();
    bool saveTape (const juce::File&, const juce::String& metaXml, juce::String& error);
    bool loadTape (const juce::File&, juce::String& metaXml, juce::String& error);
    bool isDirty() const { return dirty.load(); }
    bool exportTrack (int t, const juce::File& wav, juce::String& error) const;    // as recorded, 16-bit stereo

    // ping-pong: the tracks in sourceMask (bit per track), through their strips as heard, mixed onto
    // the target track (replacing it, in its mode); only while stopped. eraseSources frees those lanes.
    bool bounceDown (int target, int sourceMask, bool eraseSources, juce::String& error);
    // PRINT: every audible track, through its strip and the tape (SPEED, PITCH, WOW, FLUTTER, SAT,
    // HISS), mixed in stereo onto track 4; tracks 1 to 3 are freed. Only while stopped. The panel puts
    // the printed controls back to neutral so they don't act twice. undoPrint puts all four back.
    bool printDown (juce::String& error);
    bool undoPrint();
    // the cassette turned over, as on a real deck: what was recorded plays backwards, and the four
    // tracks come back in reverse order (1 is 4, 2 is 3); channel 5 stays put, reversed too. The head
    // lands where it was on the other side. Only while stopped. The faders stay with their channels.
    bool flipSide();
    int getSide() const { return side.load(); }   // 0 side A, 1 side B
    void setSideMark (int s) { side.store (s & 1); }   // a loaded tape's side (its WAVs are saved as that side plays)
    bool canUndoPrint() const { return ! undoData[0].empty() || ! undoData[1].empty() || ! undoData[2].empty() || ! undoData[3].empty(); }    // recorded or erased since the last save / load

private:
    struct Track
    {
        std::vector<int16_t*> chunks;
        std::atomic<int> used { 0 };          // chunks in use (written by the audio thread)
        std::atomic<juce::int64> length { 0 };
        std::atomic<int> source { fromA };
        std::atomic<bool> armed { false }, muted { false };
        std::atomic<float> level { 0.8f }, peak { 0.0f };
        std::vector<std::atomic<uint8_t>> view;
        std::atomic<bool> solo { false }, eqChanged { true };
        std::atomic<float> pan { 0.0f };
        std::atomic<int> mode { stereo };
        std::atomic<float> trim { 1.0f }, trimDb { 0.0f };
        std::array<std::atomic<float>, 3> eq {};
    };
    // a track's EQ filters (one set for the audio thread, fresh ones for a bounce)
    struct Strip
    {
        juce::IIRFilter f[3][2];
        void set (const Track&, double rate);
    };
    bool audible (const Track&) const;
    void renderTrack (const Track&, Strip&, double from, double step, int n, float* l, float* r) const;   // step: tape frames per output frame
    std::array<Strip, numTracks> strips;
    std::vector<float> tmpL, tmpR;
    int16_t* takeChunk();
    float sample (const Track&, juce::int64 frame, int ch) const;
    float sampleAt (const Track& t, double frame, int ch) const
    {
        const auto f0 = (juce::int64) std::floor (frame);
        const float fr = (float) (frame - (double) f0);
        const float a = sample (t, f0, ch);
        return fr < 1.0e-6f ? a : a + (sample (t, f0 + 1, ch) - a) * fr;
    }
    double tapePos = 0.0;             // the audio thread's: where the tape is, between frames when SPEED isn't 1
    juce::int64 publishedPos = 0;     // what it last told position (a different value there: someone moved the tape)
    double speedNow = 1.0;
    juce::int64 lastClickBeat = -1;
    std::vector<float> recL, recR;

    std::array<Track, numTracks> tracks;
    juce::AbstractFifo poolFifo { 64 };
    std::array<int16_t*, 64> pool {};
    std::vector<int16_t*> allChunks;      // every chunk ever made, freed at the end
    juce::CriticalSection allocLock;
    std::atomic<bool> playing { false }, recording { false }, full { false };
    std::atomic<juce::int64> position { 0 };
    std::atomic<double> rate { 48000.0 };

    double framesPerBeat() const { return rate.load() * 60.0 / juce::jlimit (30.0, 300.0, clickBpm.load()); }
    void clickAt (double frame, double fpb, float* const* out, int numOut, int i);
    std::atomic<juce::int64> countInLeft { 0 };
    std::atomic<bool> dirty { false };
    std::atomic<double> deviceRate { 48000.0 };
    int16_t* newChunk();
    double clickPhase = 0, clickFreq = 1000, clickEnv = 0;

    // wow and flutter (a delay swung slowly and quickly, with a little drift), and hiss
    struct Character
    {
        void prepare (double rate);
        void process (float* l, float* r, int n, float wow, float flutter, float hiss, float pitch, float sat);
        std::vector<float> buf[2];
        int w = 0;
        double sr = 48000, wowPh = 0, flutPh = 0, drift = 0, driftTarget = 0, pitchPh = 0;
        float hp[2] {}, lp[2] {}, prevIn[2] {};
        juce::Random rng;
    };
    Character character;

    // brickwall-style peak limiter: instant attack, smooth release, ceiling -0.3 dBFS
    struct Limiter
    {
        float gain = 1.0f;
        void process (float* const* ch, int numCh, int n, double sr, std::atomic<float>* gr);
    };
    Limiter masterLimiter;
    double sampleRateOrDefault() const { return rate.load() > 0 ? rate.load() : 48000.0; }
    std::vector<float> mixL, mixR;
    std::array<std::vector<int16_t>, numTracks> undoData;
    std::atomic<int> side { 0 };
    std::atomic<bool> winding { false }, freshStart { false };
    bool wasMoving = false;
    // tape tone: a one-pole low-pass, for slower tape (duller) and each bounce generation
    struct Dull
    {
        float z[2] {};
        void process (float* l, float* r, int n, double cutoff, double sr)
        {
            if (cutoff >= 0.45 * sr) return;
            const float a = (float) (1.0 - std::exp (-juce::MathConstants<double>::twoPi * cutoff / sr));
            for (int i = 0; i < n; ++i) { z[0] += a * (l[i] - z[0]); l[i] = z[0]; z[1] += a * (r[i] - z[1]); r[i] = z[1]; }
        }
    };
    Dull playDull;
    std::array<Dull, numTracks> recDull;
public:
    // how dull the tape is at a speed: full range at normal speed and above, the highs falling off below
    static double speedCutoff (double r) { return r >= 0.999 ? 1.0e9 : 20000.0 * r * r; }
    // a hot input on tape: clean to about -4 dBFS, then rounding off softly towards full scale
    static float tapeSat (float x)
    {
        const float a = std::abs (x);
        return a < 0.6f ? x : std::copysign (0.6f + 0.4f * std::tanh ((a - 0.6f) / 0.4f), x);
    }
private:
    // one more generation: a little hiss and a little less top, as bouncing between tracks gives
    void generationLoss (std::vector<int16_t>& frames);
    std::vector<int16_t> readTrack (int t) const;
    void writeTrack (int t, const std::vector<int16_t>& frames);
};
