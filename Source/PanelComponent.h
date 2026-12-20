#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "Skins.h"

// The FM-1, drawn to the proportions of the real one (892 x 540 here), in orange, with the firmware's
// 240 x 240 screen shown pixel for pixel. Click and hold its buttons and keys; drag its knobs.
class PanelComponent : public juce::Component, private juce::Timer
{
public:
    explicit PanelComponent (FM1Processor&);
    ~PanelComponent() override;

    static constexpr int width = 892, height = 540;
    static constexpr int screenX = 234, screenY = 42;   // the display, at whole pixels
    bool learnMode = false;   // MIDI LEARN in the top bar: click a knob, then move a controller knob

    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMove (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    bool keyStateChanged (bool isKeyDown) override;

private:
    struct Knob { juce::Point<float> c; const char* label; int role; };   // role < 0: the MASTER pot
    struct Button { juce::Rectangle<float> r; const char* label; int bit; };
    struct Key { juce::Rectangle<float> r; int semitone; const char* label; };

    void timerCallback() override;
    int knobAt (juce::Point<float>) const;
    int buttonAt (juce::Point<float>) const;
    int keyAt (juce::Point<float>) const;
    void drawKnob (juce::Graphics&, const Knob&, float angle);
    void drawButton (juce::Graphics&, const Button&, bool down, bool lit, bool green);
    void drawKey (juce::Graphics&, const Key&, bool on);
    void showKnobMenu (int index);
    int learnShown = -1;

    FM1Processor& proc;
    struct Palette
    {
        juce::Colour body1, body2, tray, bed, key1, key2, keyShadow, slit, keyOn1, keyOn2, slitOn;
        juce::Colour face, faceShadow, faceLit, faceInk, keyInk, bodyInk, screw, accent, bezel { 0xff0b0b0c };
        void set (const Skin&);
    } pal;
    int skinShown = -1;
    void showSkinMenu();
    juce::Image screen { juce::Image::RGB, fwScreenSize, fwScreenSize, true };
    std::vector<uint16_t> pixels;
    uint32_t serial = 0xFFFFFFFFu;
    std::vector<Knob> knobs;
    std::vector<Button> buttons;
    std::vector<Key> keys;

    int dragKnob = -1;
    float dragAccum = 0;
    int mouseButton = -1, mouseKey = -1;
    uint32_t mouseButtons = 0, mouseKeys = 0, typingKeys = 0;
    uint32_t shownLit = 0, shownKeys = 0;
    float masterShown = -1;
    std::array<int, FWE_N> turnsShown {};
};
