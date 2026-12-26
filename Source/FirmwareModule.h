#pragma once
#include <juce_core/juce_core.h>
#include <cstdint>

// One FM-1 firmware, built as a shared library that exports fm1-native's fw.h interface.
// Every firmware keeps its state in globals, so each plugin instance loads its own private copy of
// the library file: two instances of the same firmware then never share state.
struct FwApi
{
    uint32_t (*rate)() = nullptr;
    uint32_t (*saveSize)() = nullptr;
    void (*saveGet)(uint8_t*) = nullptr;
    void (*savePut)(const uint8_t*) = nullptr;
    uint32_t (*saveWrites)() = nullptr;
    void (*boot)() = nullptr;
    void (*render)(uint32_t, float*, float*) = nullptr;
    const uint16_t* (*screen)() = nullptr;
    void (*buttons)(uint32_t) = nullptr;
    void (*keys)(uint32_t) = nullptr;
    void (*enc)(int, int) = nullptr;
    void (*master)(uint32_t) = nullptr;
    void (*midi)(uint8_t, uint8_t, uint8_t) = nullptr;
    uint32_t (*lit)() = nullptr;
    const char* (*emuError)() = nullptr;    // the emulator engine only: why its firmware stopped ("" = it runs)
    void (*savePutForeign)(const uint8_t*) = nullptr;   // the emulator engine only: a save from another build (keeps its settings only)
};

class FirmwareModule
{
public:
    // a native build (a shared library), or an FM-1 package (.fwsc) that runs on the emulator engine
    static std::unique_ptr<FirmwareModule> load (const juce::File& library, const juce::String& id, juce::String& error);
    static juce::File emulatorEngine();     // fm1emu: in the plugin's bundle, else beside its binary
    bool emulated = false;
    ~FirmwareModule();

    FwApi api;
    juce::String id;
    juce::String build;     // which build of the firmware this is (a hash of its file): saves from another build need care
    uint32_t rate = 44100;

private:
    FirmwareModule() = default;
    juce::DynamicLibrary lib;
    juce::File privateCopy;
};

// fw.h's numbering
enum FwButton { FWB_FX, FWB_SCL, FWB_ENV, FWB_LFO, FWB_EDIT, FWB_GLO, FWB_HOME, FWB_SAVE, FWB_ARP, FWB_SEQ,
                FWB_PLAY, FWB_REC, FWB_OCTDN, FWB_OCTUP, FWB_N };
enum FwEncoder { FWE_SELECT, FWE_ALGO, FWE_PRESET, FWE_K1, FWE_K2, FWE_K3, FWE_K4, FWE_N };
constexpr int fwNumKeys = 27;       // F3 .. G5
constexpr int fwFirstNote = 53;     // F3
constexpr int fwScreenSize = 240;
