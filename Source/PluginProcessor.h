#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include "FirmwareModule.h"
#include "Library.h"
#include "Controller.h"
#include "Companion.h"
#include <array>

// The plugin: runs one FM-1 firmware natively. Every call into the firmware happens on the audio
// thread (firmwares are not thread-safe); the editor talks to it through a queue and reads the screen,
// the lights and the held keys from buffers the audio thread fills.
class FM1Processor : public juce::AudioProcessor, private juce::Timer
{
public:
    FM1Processor();
    ~FM1Processor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }
    const juce::String getName() const override { return "FM-1 Native"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}
    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    // firmware
    bool loadFirmware (const juce::String& id, const juce::MemoryBlock* save = nullptr);
    juce::String getFirmwareId() const;
    juce::String getLoadError() const
    {
        if (emuHalted.load() && loadError.isEmpty())
            return "This firmware stopped on the FM-1 emulator. Some firmwares do things the emulator can't run yet.";
        return loadError;
    }
    bool isEmulated() const { return emulatedNow.load(); }   // the firmware runs on the FM-1 emulator
    uint32_t getFirmwareRate() const { return fwRate.load(); }

    // from the editor
    void setButtons (uint32_t mask)  { uiButtons.store (mask); }
    void setKeys (uint32_t mask)     { uiKeys.store (mask); }
    void turnEncoder (int role, int steps);
    uint32_t getButtonsHeld() const { return uiButtons.load() | controller->buttons.load(); }

    // to the editor
    bool copyScreen (uint16_t* dst, uint32_t& serial) const;   // true when there is a newer screen than serial
    uint32_t getLit() const          { return lit.load(); }
    uint32_t getKeysHeld() const     { return uiKeys.load() | midiKeys.load() | controller->keys.load() | bspKeys.load(); }
    float getPeak()                  { return peak.exchange (0.0f); }
    double getHostBpm() const        { return hostBpm.load(); }
    bool isHostPlaying() const       { return hostPlaying.load(); }
    uint32_t getMidiActivity() const { return midiActivity.load(); }
    uint32_t getLastMidi() const     { return lastMidi.load(); }   // status << 16 | data1 << 8 | data2, 0 = none yet
    float getCpu() const             { return cpu.load(); }
    int getEncoderTurns (int role) const { return encTurns[(size_t) role].load(); }

    // MIDI CCs that turn the panel's knobs: target 0..6 = the encoders (FwEncoder), 7 = MASTER.
    // Defaults are the BeatStep's factory CCs; right-click a knob to learn another.
    static constexpr int numCcTargets = 8, ccMaster = 7;
    int getCc (int target) const { return ccMap[(size_t) target].load(); }
    void setCc (int target, int cc);
    void resetCcs (int layout = 0);    // 0: BeatStep knobs 1-8 (instance A), 1: knobs 9-16 (instance B)
    void learnCc (int target) { learnTarget.store (target); }
    int getLearnTarget() const { return learnTarget.load(); }

    juce::AudioProcessorValueTreeState params;
    juce::SharedResourcePointer<Library> library;
    std::atomic<int> uiScaleStep { 0 };   // 0 = automatic
    std::unique_ptr<Controller> controller;   // hardware this instance opens itself (an FM-1 with VIBE FM Link...)
    int getChannel() const { return juce::roundToInt (channelParam->load()); }   // host MIDI: 0 = all, else 1..16

    // the BeatStep Pro companion (Companion.h): which FM-1 this instance is, A (0) or B (1)
    juce::SharedResourcePointer<BeatStepPro> beatstep;
    int getSide() const { return side.load(); }
    void setSide (int s) { side.store (juce::jlimit (0, 2, s)); }   // 0 A, 1 B, 2 C
    // the panel's skin (Skins.h): one of M-VAVE's stock finishes, kept with this FM-1's state
    int getSkin() const { return skin.load(); }
    void setSkin (int s) { skin.store (s); }
    void companionMidi (uint8_t s, uint8_t a, uint8_t b);   // from the companion's MIDI thread
    void companionKnob (int target, uint8_t value);
    void companionTurn (int target, int delta);              // a relative knob
    void companionKey (int key, bool down)                   // a pad: one of the FM-1's keys
    {
        if (down) bspKeys.fetch_or (1u << key); else bspKeys.fetch_and (~(1u << key));
    }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout makeLayout();
    void timerCallback() override;
    void renderOut (float* l, float* r, int n);
    void resetResampler();

    juce::SpinLock moduleLock;
    std::unique_ptr<FirmwareModule> module;     // used by the audio thread under moduleLock
    juce::String firmwareId, loadError, firmwareBuild;
    mutable juce::CriticalSection idLock;
    std::atomic<uint32_t> fwRate { 44100 };

    // commands
    struct Cmd { int role, steps; };
    juce::AbstractFifo fifo { 256 };
    std::array<Cmd, 256> cmds;
    std::atomic<uint32_t> uiButtons { 0 }, uiKeys { 0 }, midiKeys { 0 };
    uint32_t sentButtons = 0, sentKeys = 0;
    std::array<std::atomic<int>, FWE_N> encTurns {};
    float lastMacro[4] { -1, -1, -1, -1 };
    std::array<std::atomic<int>, numCcTargets> ccMap {};
    std::atomic<int> learnTarget { -1 };
    int lastCcValue[16][128];
    bool handleCc (FwApi&, uint8_t status, uint8_t cc, uint8_t value);
    float lastMaster = -1;
    std::atomic<float>* masterParam = nullptr;
    std::atomic<float>* macroParam[4] {};
    std::atomic<float>* syncParam = nullptr;
    std::atomic<float>* channelParam = nullptr;
    juce::SpinLock encoderWriteLock;

    // from the BeatStep Pro (one writer: its MIDI thread); status 0 = a knob: data1 target, data2 value
    std::atomic<int> side { 0 };
    std::atomic<int> skin { 2 };   // orange, the look this app has always had
    std::atomic<uint32_t> bspKeys { 0 };
    juce::AbstractFifo companionFifo { 1024 };
    std::array<std::array<uint8_t, 3>, 1024> companionQueue {};
    int lastKnobValue[numCcTargets] { -1, -1, -1, -1, -1, -1, -1, -1 };
    void applyKnob (FwApi&, int target, int value);   // the editor and a controller both turn knobs

    // audio: the firmware's rate to the host's
    double hostRate = 48000.0;
    double ratio = 1.0;
    std::vector<float> inL, inR;
    int inCount = 0;
    juce::LagrangeInterpolator interpL, interpR;

    // MIDI clock from the host's transport
    bool wasPlaying = false;
    double lastClockPos = 0.0;

    // to the editor
    std::array<std::vector<uint16_t>, 2> screens;
    std::atomic<int> screenFront { 0 };
    std::atomic<uint32_t> screenSerial { 0 };
    double samplesToScreen = 0;
    std::atomic<uint32_t> lit { 0 };
    std::atomic<float> peak { 0.0f }, cpu { 0.0f };
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<bool> hostPlaying { false };
    std::atomic<uint32_t> midiActivity { 0 }, lastMidi { 0 };

    // saves: the audio thread copies the firmware's save image here after it changes
    juce::CriticalSection saveLock;
    juce::MemoryBlock saveImage;
    std::atomic<bool> saveDirty { false };
    std::atomic<bool> emulatedNow { false }, emuHalted { false };
    juce::File saveFile (const juce::String& id, bool emulated) const;   // a native build's saves and the emulator's differ
    uint32_t lastSaveWrites = 0;
    double samplesSinceSaveCheck = 0;

    JUCE_DECLARE_WEAK_REFERENCEABLE (FM1Processor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (FM1Processor)
};
