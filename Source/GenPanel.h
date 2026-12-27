#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Generative.h"
#include "KnobLook.h"

// The app's GEN view: the four generative voices down the left, the picked voice's 16 x 8 grid (lit like
// a monome: brighter is louder, the playhead sweeps across), and its settings below. Drawn at the FM-1's
// size (1240 x 720) and scaled to the window like the 4-track.
class GenPanel : public juce::Component, private juce::Timer
{
public:
    explicit GenPanel (Generative&);
    ~GenPanel() override;
    static constexpr int baseW = 1240, baseH = 720;
    std::function<void()> onChange;              // something to save
    std::function<juce::String()> transportText; // what the clock is doing, for the header

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void select (int v);
    bool keyPressed (const juce::KeyPress&) override;   // up and down: the previous or next preset

private:
    void timerCallback() override;
    void showVoice();
    void changed() { if (onChange) onChange(); }
    juce::Rectangle<int> card (int v) const { return { 20, 104 + v * 142, 286, 132 }; }
    juce::Rectangle<int> lamp (int v) const { return card (v).withSize (34, 34).translated (card (v).getWidth() - 46, 12); }
    static constexpr int gx = 340, gy = 104, pitch = 54, cell = 46;
    juce::Rectangle<int> gridArea() const { return { gx - 14, gy - 14, Generative::cols * pitch + 20, Generative::rows * pitch + 20 }; }
    bool cellAt (juce::Point<int>, int& row, int& col) const;
    // presets: the ready-made ones, then yours
    juce::Rectangle<int> presetBox() const { return { 100, 26, 330, 32 }; }
    juce::Rectangle<int> prevBox() const   { return { 436, 26, 32, 32 }; }
    juce::Rectangle<int> nextBox() const   { return { 472, 26, 32, 32 }; }
    juce::Rectangle<int> saveBox() const   { return { 512, 26, 70, 32 }; }
    void showPresetMenu();
    void stepPreset (int dir);
    void loadPreset (int index);         // 0.. built-ins, then user presets
    void savePreset();
    juce::String presetCredit() const;
    std::unique_ptr<juce::AlertWindow> saveWindow;

    Generative& gen;
    int selected = 0;
    int dragRow = -1, dragCol = -1;
    KnobLook look;
    juce::ComboBox key, scale, kind, target, channel, rate, octave;
    juce::TextButton randomBtn { "RANDOM" }, clearBtn { "CLEAR" };
    juce::Slider knob[Generative::numParams + 2];    // the kind's four, then GATE and VEL
};
