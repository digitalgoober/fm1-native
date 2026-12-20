#include "FxPanel.h"

FxPanel::FxPanel (FxChain& f, const juce::String& t, std::function<void()> c) : fx (f), title (t), changed (std::move (c))
{
    combo (dac, FxChain::numDacs, FxChain::dacName, fx.dac);
    combo (mod, FxChain::numMods, FxChain::modName, fx.mod);
    combo (delay, FxChain::numDelays, FxChain::delayName, fx.delay);
    combo (div, FxChain::numDivisions, FxChain::divisionName, fx.delayDiv);
    combo (verb, FxChain::numVerbs, FxChain::verbName, fx.verb);
    dac.onChange = [this] { fx.dac = dac.getSelectedId() - 1; repaint(); if (changed) changed(); };
    div.setTooltip ("delay time, synced to the tempo");
    knob (rate, "RATE", fx.modRate, 0, 1, 0.35);
    knob (depth, "DEPTH", fx.modDepth, 0, 1, 0.5);
    knob (modMix, "MIX", fx.modMix, 0, 1, 0.5);
    knob (feedback, "FEEDBK", fx.delayFeedback, 0, 0.95, 0.4);
    knob (delayMix, "MIX", fx.delayMix, 0, 1, 0.3);
    knob (size, "SIZE", fx.verbSize, 0, 1, 0.6);
    knob (verbMix, "MIX", fx.verbMix, 0, 1, 0.25);
    setSize (labelW + comboW + 3 * 64 + 40, 30 + 4 * rowH + 10);
}

FxPanel::~FxPanel()
{
    for (auto* k : { &rate, &depth, &modMix, &feedback, &delayMix, &size, &verbMix }) k->s.setLookAndFeel (nullptr);
}

void FxPanel::combo (juce::ComboBox& b, int count, const char* (*name) (int), std::atomic<int>& v)
{
    for (int i = 0; i < count; ++i) b.addItem (name (i), i + 1);
    b.setSelectedId (v.load() + 1, juce::dontSendNotification);
    b.setColour (juce::ComboBox::backgroundColourId, Theme::paper);
    b.setColour (juce::ComboBox::textColourId, Theme::ink);
    b.setColour (juce::ComboBox::outlineColourId, Theme::ink);
    b.setColour (juce::ComboBox::arrowColourId, Theme::ink);
    b.onChange = [this, &b, &v] { v = b.getSelectedId() - 1; if (changed) changed(); };
    addAndMakeVisible (b);
}

void FxPanel::knob (Knob& k, const char* label, std::atomic<float>& v, double lo, double hi, double def)
{
    k.label = label;
    k.s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
    k.s.setRange (lo, hi, 0.0);
    k.s.setValue (v.load(), juce::dontSendNotification);
    k.s.setDoubleClickReturnValue (true, def);
    k.s.setLookAndFeel (&look);
    k.s.onValueChange = [this, &k, &v] { v = (float) k.s.getValue(); if (changed) changed(); };
    addAndMakeVisible (k.s);
}

void FxPanel::resized()
{
    const int x0 = labelW, kx = labelW + comboW + 20;
    auto row = [&] (int i) { return 30 + i * rowH; };
    dac.setBounds (x0, row (0) + 8, comboW + 3 * 64, 26);
    mod.setBounds (x0, row (1) + 20, comboW, 26);
    delay.setBounds (x0, row (2) + 8, comboW, 26);
    div.setBounds (x0, row (2) + 38, comboW, 24);
    verb.setBounds (x0, row (3) + 20, comboW, 26);
    auto place = [&] (Knob& k, int r, int col) { k.s.setBounds (kx + col * 64, row (r) + 4, 44, 44); };
    place (rate, 1, 0); place (depth, 1, 1); place (modMix, 1, 2);
    place (feedback, 2, 0); place (delayMix, 2, 1);
    place (size, 3, 0); place (verbMix, 3, 1);
}

void FxPanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::paper);
    g.setColour (Theme::ink);
    g.setFont (Theme::mono (13.0f, true));
    g.drawText (title, 12, 6, getWidth() - 24, 18, juce::Justification::left);
    g.setFont (Theme::mono (11.0f));
    const char* rows[] = { "DAC", "MOD", "DELAY", "REVERB" };
    for (int i = 0; i < 4; ++i)
    {
        const int y = 30 + i * rowH;
        g.setColour (Theme::ink.withAlpha (0.15f));
        g.fillRect (12, y, getWidth() - 24, 1);
        g.setColour (Theme::ink);
        g.drawText (rows[i], 12, y + 12, labelW - 12, 18, juce::Justification::left);
    }
    g.setColour (Theme::ink.withAlpha (0.6f));
    g.drawText (FxChain::dacInfo (fx.dac.load()), labelW, 30 + 38, getWidth() - labelW - 12, 18, juce::Justification::left);
    g.setColour (Theme::ink);
    for (auto* k : { &rate, &depth, &modMix, &feedback, &delayMix, &size, &verbMix })
    {
        auto b = k->s.getBounds();
        g.drawText (k->label, b.getX() - 10, b.getBottom(), b.getWidth() + 20, 14, juce::Justification::centred);
    }
}
