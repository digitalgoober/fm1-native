#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "FxChain.h"
#include "KnobLook.h"

// One FM-1's DAC and effects in one row: the DAC, six effect buttons you punch in and out (any number at
// once; they run left to right), and three CTRL knobs and a TYPE for the effect you touched last.
// It sits above each FM-1 in the app, and pops up from the 4-track deck's FX buttons. It follows the
// chain, so changes made in one place show in the other.
class FxPanel : public juce::Component, private juce::Timer
{
public:
    FxPanel (FxChain&, const juce::String& title, std::function<void()> changed);
    ~FxPanel() override;
    static constexpr int stripW = 1240, stripH = 92;
    void setTitle (const juce::String& t) { title = t; repaint(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void select (int slot);
    int getSelected() const { return selected; }
    // the app's clock button (a polyrhythm against the shared clock), when set
    std::function<juce::String()> clockText;
    std::function<void()> onClock;
    static juce::Rectangle<int> clockButton() { return { 168, 5, 60, 22 }; }

private:
    void timerCallback() override;    // shows changes made elsewhere
    juce::Rectangle<int> button (int slot) const { return { 254 + slot * 96, 14, 88, 64 }; }
    void showKnobs();

    FxChain& fx;
    juce::String title;
    std::function<void()> changed;
    KnobLook look;
    juce::ComboBox dac, type;
    juce::Slider knob[3];
    int selected = FxChain::slotFilter;
};
