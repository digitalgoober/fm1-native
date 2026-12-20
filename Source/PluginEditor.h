#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "PanelComponent.h"
#include "HubComponent.h"

// A clickable list for the sidebar.
class SideList : public juce::Component
{
public:
    struct Item { juce::String text, right; bool on = false, header = false, dark = false; };
    std::vector<Item> items;
    std::function<void (int)> onClick, onRightClick;
    static constexpr int rowH = 27;

    void setItems (std::vector<Item> i) { items = std::move (i); setSize (getWidth(), juce::jmax (1, (int) items.size() * rowH)); repaint(); }
    void paint (juce::Graphics&) override;
    void mouseUp (const juce::MouseEvent& e) override;
};

class FM1Editor : public juce::AudioProcessorEditor, private juce::ChangeListener, private juce::Timer
{
public:
    explicit FM1Editor (FM1Processor&);
    ~FM1Editor() override;

    static constexpr int baseW = 1240, baseH = 720;
    // in the FM-1 Native app's two-FM-1 window, which scales the editors itself: always 1240 x 720
    void setFixedScale (bool f) { fixedScale = f; applyScale(); }
    void paint (juce::Graphics&) override {}
    void resized() override;

private:
    struct Content : public juce::Component
    {
        explicit Content (FM1Editor& e) : ed (e) {}
        void paint (juce::Graphics&) override;
        void mouseUp (const juce::MouseEvent&) override;
        FM1Editor& ed;
    };

    void changeListenerCallback (juce::ChangeBroadcaster*) override { refreshSidebar(); content.repaint(); }
    void timerCallback() override;
    void showPage (bool hub);
    void refreshSidebar();
    void play (const juce::String& id);
    void applyScale();
    void showScaleMenu();
    juce::Rectangle<int> navPlay() const   { return { 205, 13, 62, 28 }; }
    juce::Rectangle<int> navHub() const    { return { 267, 13, 128, 28 }; }
    juce::Rectangle<int> syncArea() const  { return { baseW - 380, 14, 120, 28 }; }
    juce::Rectangle<int> learnArea() const      { return { 405, 13, 100, 28 }; }
    juce::Rectangle<int> sideArea() const       { return { 527, 14, 70, 28 }; }
    juce::Rectangle<int> controllerArea() const { return { 605, 14, 165, 28 }; }
    juce::Rectangle<int> channelArea() const    { return { baseW - 460, 14, 72, 28 }; }
    void showControllerMenu();
    void showChannelMenu();
    void showSideMenu();
    juce::Rectangle<int> scaleArea() const { return { baseW - 252, 14, 46, 28 }; }
    juce::Rectangle<int> hubButton() const { return { 12, baseH - 32 - 44 - 12, 206, 32 }; }

    FM1Processor& proc;
    Content content { *this };
    PanelComponent panel;
    HubComponent hub;
    juce::Viewport sideView;
    SideList side;
    bool hubShown = false;
    bool fixedScale = false;
    double displayScale = 1.0;
    float meter = 0;
    uint32_t lastMidi = 0;
    int midiFlash = 0;
    friend struct Content;
};
