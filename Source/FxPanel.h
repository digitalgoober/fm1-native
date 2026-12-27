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
    static constexpr int stripW = 1240, stripH = 92, narrowW = 920;
    // as wide as a compact FM-1 (the app's several-FM-1s view): the same controls, closer together
    void setNarrow (bool n) { if (n != narrow) { narrow = n; setSize (n ? narrowW : stripW, stripH); resized(); repaint(); } }
    int stripWidth() const { return narrow ? narrowW : stripW; }
    void setTitle (const juce::String& t) { title = t; repaint(); }
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void select (int slot);
    int getSelected() const { return selected; }
    // the app's clock button (a polyrhythm against the shared clock), when set
    std::function<juce::String()> clockText;
    std::function<void()> onClock;
    juce::Rectangle<int> clockButton() const { return narrow ? juce::Rectangle<int> { 98, 6, 70, 22 } : juce::Rectangle<int> { 168, 5, 60, 22 }; }

private:
    void timerCallback() override;    // shows changes made elsewhere
    juce::Rectangle<int> button (int slot) const { return narrow ? juce::Rectangle<int> { 184 + slot * 76, 12, 70, 66 } : juce::Rectangle<int> { 254 + slot * 96, 14, 88, 64 }; }
    bool narrow = false;
    void showKnobs();

    FxChain& fx;
    juce::String title;
    std::function<void()> changed;
    KnobLook look;
    juce::ComboBox dac, type;
    juce::Slider knob[3];
    int selected = FxChain::slotFilter;
};
