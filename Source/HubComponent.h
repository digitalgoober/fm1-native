#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"

// The Firmware Hub page: the Hub's catalogue, which of its firmwares have a build for this computer,
// and one-click download and install into the plugin.
class HubComponent : public juce::Component, private juce::ListBoxModel, private juce::ChangeListener, private juce::Timer
{
public:
    explicit HubComponent (FM1Processor&);
    ~HubComponent() override;

    enum class Filter { all, synth, drums, groove, other, installed, updates, favorites };
    enum class Sort { newest, stars, name };
    void setFilter (Filter f) { filter = f; rebuild(); }
    void setSort (Sort s) { sort = s; rebuild(); }
    Filter getFilter() const { return filter; }
    void setAvailableOnly (bool on) { availableOnly.setToggleState (on, juce::dontSendNotification); rebuild(); }
    bool getAvailableOnly() const { return availableOnly.getToggleState(); }
    std::function<void()> onFiltersChanged;              // the sidebar's counts need redrawing
    Sort getSort() const { return sort; }
    int countFor (Filter) const;

    std::function<void (const juce::String&)> onLoad;   // a firmware was installed or picked: play it

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    int getNumRows() override { return rows.size(); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void changeListenerCallback (juce::ChangeBroadcaster*) override { rebuild(); }
    void timerCallback() override;
    void rebuild();
    bool matches (const HubFirmware&, Filter) const;
    juce::Rectangle<int> actionArea (int w, int h) const { return { w - 172, 10, 150, h - 20 }; }

    FM1Processor& proc;
    juce::ListBox list { "hub", this };
    juce::TextEditor search;
    juce::TextButton refresh { "REFRESH" }, fromFile { "INSTALL FILE" }, updateAll { "UPDATE ALL" }, getAll { "GET ALL" }, availableOnly { "AVAILABLE ONLY" };
    juce::Array<HubFirmware> rows;
    Filter filter = Filter::all;
    Sort sort = Sort::newest;
    std::unique_ptr<juce::FileChooser> chooser;
};
