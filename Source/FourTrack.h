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
    static constexpr int numTracks = 4;
    static constexpr int chunkFrames = 1 << 16;        // ~1.4 s at 48 kHz
    static constexpr int maxChunks = 1024;             // ~23 minutes a track at 48 kHz
    static constexpr int overviewFrames = 2048;        // one peak per this many frames, for the panel
    enum Source { fromA = 0, fromB = 1, fromBoth = 2 };

    FourTrack();
    ~FourTrack();

    // the audio thread: what the FM-1s play now (stereo each) in, the tape's playback added to out
    void prepare (double sampleRate);
    void process (const float* const* a, const float* const* b, float* const* out, int numOut, int n);

    // the transport (message thread)
    void play();
    void record();
    void stop();
    void rewind();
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
    std::atomic<float> outPeak[2] { {0.0f}, {0.0f} };   // the app's output, for the master meter (the app's mixer writes it)
    int countInBeat() const { const int b = countInLeft.load(); return b > 0 ? 4 - (int) ((b - 1) / juce::jmax (1.0, framesPerBeat())) : 0; }

    // the mix of the four tracks (mutes and levels as set) to a 24-bit WAV, and with stems each track
    // to one of its own beside it; only while stopped (the caller runs it off the message thread)
    bool bounce (const juce::File& mix, bool stems, juce::String& error);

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
        std::array<std::atomic<float>, 3> eq {};
    };
    // a track's EQ filters (one set for the audio thread, fresh ones for a bounce)
    struct Strip
    {
        juce::IIRFilter f[3][2];
        void set (const Track&, double rate);
    };
    bool audible (const Track&) const;
    void renderTrack (const Track&, Strip&, juce::int64 from, int n, float* l, float* r) const;
    std::array<Strip, numTracks> strips;
    std::vector<float> tmpL, tmpR;
    int16_t* takeChunk();
    float sample (const Track&, juce::int64 frame, int ch) const;

    std::array<Track, numTracks> tracks;
    juce::AbstractFifo poolFifo { 64 };
    std::array<int16_t*, 64> pool {};
    std::vector<int16_t*> allChunks;      // every chunk ever made, freed at the end
    juce::CriticalSection allocLock;
    std::atomic<bool> playing { false }, recording { false }, full { false };
    std::atomic<juce::int64> position { 0 };
    std::atomic<double> rate { 48000.0 };

    double framesPerBeat() const { return rate.load() * 60.0 / juce::jlimit (30.0, 300.0, clickBpm.load()); }
    void clickAt (juce::int64 frame, double fpb, float* const* out, int numOut, int i);
    std::atomic<juce::int64> countInLeft { 0 };
    double clickPhase = 0, clickFreq = 1000, clickEnv = 0;
};
