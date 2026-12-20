#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "FxChain.h"
#include "KnobLook.h"

// One FM-1's DAC and effects, in a pop-up from the app's FX A / FX B buttons
class FxPanel : public juce::Component
{
public:
    FxPanel (FxChain&, const juce::String& title, std::function<void()> changed);
    ~FxPanel() override;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Knob { juce::Slider s; const char* label; };
    void knob (Knob&, const char* label, std::atomic<float>& v, double lo, double hi, double def);
    void combo (juce::ComboBox&, int count, const char* (*name) (int), std::atomic<int>& v);

    FxChain& fx;
    juce::String title;
    std::function<void()> changed;
    KnobLook look;
    juce::ComboBox dac, mod, delay, div, verb;
    Knob rate, depth, modMix, feedback, delayMix, size, verbMix;
    static constexpr int rowH = 70, labelW = 74, comboW = 150;
};
