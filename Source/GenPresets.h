#pragma once
#include "Generative.h"
#include <vector>

// GEN's ready-made patches: each sets the key and all four voices. They recreate well-known generative
// ideas (traditional rhythms that Euclid's algorithm finds, Turing-machine melodies, tape-loop phasing...)
// in GEN's own voices; no outside code or data is used, and each names what it is after. Your own patches
// are files in FM-1 Native's "gen presets" folder.
struct GenPreset
{
    const char* name;
    const char* credit;
    void (*apply) (Generative&);
};

const std::vector<GenPreset>& genPresets();

// your own: saved and loaded by name
juce::File genPresetFolder();
juce::StringArray userGenPresets();
bool saveGenPreset (const Generative&, const juce::String& name);
bool loadGenPreset (Generative&, const juce::String& name);
bool deleteGenPreset (const juce::String& name);
