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
    // the app's view of several FM-1s at once: just a header and the FM-1 (no library sidebar or footer),
    // so it can be drawn bigger; firmwares are picked from the header's FIRMWARE menu
    static constexpr int compactW = 920, compactH = 604;
    void setCompact (bool c);
    bool isCompact() const { return compact; }
    int contentW() const { return compact ? compactW : baseW; }
    int contentH() const { return compact ? compactH : baseH; }
    std::function<void()> onWantsRoom;    // compact, and the Firmware Hub was asked for: show this FM-1 on its own
    void paint (juce::Graphics&) override {}
    void resized() override;
    bool keyPressed (const juce::KeyPress&) override;    // up and down: the previous or next firmware in the library

private:
    struct Content : public juce::Component
    {
        explicit Content (FM1Editor& e) : ed (e) {}
        void paint (juce::Graphics&) override;
        void paintCompact (juce::Graphics&);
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
    juce::Rectangle<int> navPlay() const   { return compact ? juce::Rectangle<int>() : juce::Rectangle<int> { 205, 13, 62, 28 }; }
    juce::Rectangle<int> navHub() const    { return compact ? juce::Rectangle<int>() : juce::Rectangle<int> { 267, 13, 128, 28 }; }
    juce::Rectangle<int> syncArea() const  { return compact ? juce::Rectangle<int>() : juce::Rectangle<int> { baseW - 380, 14, 120, 28 }; }
    juce::Rectangle<int> firmwareArea() const   { return compact ? juce::Rectangle<int> { 14, 10, 250, 30 } : juce::Rectangle<int>(); }
    juce::Rectangle<int> learnArea() const      { return compact ? juce::Rectangle<int> { 272, 10, 110, 30 } : juce::Rectangle<int> { 405, 13, 100, 28 }; }
    juce::Rectangle<int> sideArea() const       { return compact ? juce::Rectangle<int> { 400, 10, 84, 30 } : juce::Rectangle<int> { 527, 14, 70, 28 }; }
    juce::Rectangle<int> controllerArea() const { return compact ? juce::Rectangle<int> { 492, 10, 210, 30 } : juce::Rectangle<int> { 605, 14, 165, 28 }; }
    juce::Rectangle<int> channelArea() const    { return compact ? juce::Rectangle<int> { 710, 10, 80, 30 } : juce::Rectangle<int> { baseW - 460, 14, 72, 28 }; }
    void showFirmwareMenu();
    void showControllerMenu();
    void showChannelMenu();
    void showSideMenu();
    juce::Rectangle<int> scaleArea() const { return compact ? juce::Rectangle<int>() : juce::Rectangle<int> { baseW - 252, 14, 46, 28 }; }
    juce::Rectangle<int> hubButton() const { return compact ? juce::Rectangle<int>() : juce::Rectangle<int> { 12, baseH - 32 - 44 - 12, 206, 32 }; }
    void placePanel();

    FM1Processor& proc;
    Content content { *this };
    PanelComponent panel;
    HubComponent hub;
    juce::Viewport sideView;
    SideList side;
    bool hubShown = false;
    bool fixedScale = false;
    bool compact = false;
    juce::String pendingId;    // up/down held: loaded once the keys rest
    int pendingTicks = 0;
    bool wasFocused = false;
    void stepFirmware (int dir);
    double displayScale = 1.0;
    float meter = 0;
    uint32_t lastMidi = 0;
    int midiFlash = 0;
    friend struct Content;
};
