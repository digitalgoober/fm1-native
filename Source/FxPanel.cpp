#include "FxPanel.h"

FxPanel::FxPanel (FxChain& f, const juce::String& t, std::function<void()> c) : fx (f), title (t), changed (std::move (c))
{
    auto style = [] (juce::ComboBox& b)
    {
        b.setColour (juce::ComboBox::backgroundColourId, Theme::paper);
        b.setColour (juce::ComboBox::textColourId, Theme::ink);
        b.setColour (juce::ComboBox::outlineColourId, Theme::ink);
        b.setColour (juce::ComboBox::arrowColourId, Theme::ink);
    };
    for (int i = 0; i < FxChain::numDacs; ++i) dac.addItem (FxChain::dacName (i), i + 1);
    dac.setSelectedId (fx.dac.load() + 1, juce::dontSendNotification);
    dac.onChange = [this] { fx.dac = dac.getSelectedId() - 1; repaint(); if (changed) changed(); };
    style (dac);
    addAndMakeVisible (dac);

    style (type);
    type.onChange = [this]
    {
        if (type.getSelectedId() <= 0) return;
        const int t = type.getSelectedId() - 1;
        if (t == fx.type[selected].load()) return;
        fx.type[selected] = t;
        if (selected == FxChain::slotMfx) fx.resetSlot (selected);   // a different effect: its own starting CTRLs
        showKnobs();
        repaint();
        if (changed) changed();
    };
    addChildComponent (type);

    for (int k = 0; k < 3; ++k)
    {
        auto& s = knob[k];
        s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        s.setRange (0.0, 1.0, 0.0);
        s.setLookAndFeel (&look);
        s.onValueChange = [this, k] { fx.ctrl[selected][k] = (float) knob[k].getValue(); repaint(); if (changed) changed(); };
        s.onDragStart = s.onDragEnd = [this] { repaint(); };
        addAndMakeVisible (s);
    }
    setSize (stripW, stripH);
    select (selected);
    startTimerHz (8);
}

FxPanel::~FxPanel()
{
    for (auto& k : knob) k.setLookAndFeel (nullptr);
}

void FxPanel::select (int slot)
{
    selected = juce::jlimit (0, FxChain::numSlots - 1, slot);
    type.clear (juce::dontSendNotification);
    const int nt = FxChain::numTypes (selected);
    for (int i = 0; i < nt; ++i) type.addItem (FxChain::typeName (selected, i), i + 1);
    if (nt > 0) type.setSelectedId (fx.type[selected].load() + 1, juce::dontSendNotification);
    type.setVisible (nt > 0);
    showKnobs();
    repaint();
}

void FxPanel::showKnobs()
{
    for (int k = 0; k < 3; ++k)
    {
        knob[k].setValue (fx.ctrl[selected][k].load(), juce::dontSendNotification);
        knob[k].setDoubleClickReturnValue (true, FxChain::defaultCtrl (selected, fx.type[selected].load(), k));
    }
}

void FxPanel::timerCallback()
{
    if (! dac.isPopupActive() && dac.getSelectedId() != fx.dac.load() + 1) { dac.setSelectedId (fx.dac.load() + 1, juce::dontSendNotification); repaint(); }
    if (type.isVisible() && ! type.isPopupActive() && type.getSelectedId() != fx.type[selected].load() + 1)
        type.setSelectedId (fx.type[selected].load() + 1, juce::dontSendNotification);
    for (int k = 0; k < 3; ++k)
        if (! knob[k].isMouseButtonDown() && std::abs (knob[k].getValue() - fx.ctrl[selected][k].load()) > 1e-4)
            knob[k].setValue (fx.ctrl[selected][k].load(), juce::dontSendNotification);
    repaint();   // the buttons' lamps, if they changed elsewhere
}

void FxPanel::resized()
{
    dac.setBounds (14, 32, 214, 26);
    for (int k = 0; k < 3; ++k) knob[k].setBounds (858 + k * 72, 12, 46, 46);
    type.setBounds (1078, 34, 150, 26);
}

void FxPanel::mouseUp (const juce::MouseEvent& e)
{
    if (onClock && clockButton().contains (e.getPosition())) { onClock(); return; }
    for (int s = 0; s < FxChain::numSlots; ++s)
        if (button (s).contains (e.getPosition()) && button (s).contains (e.getMouseDownPosition()))
        {
            // a click punches it in or out (and picks it for the CTRL knobs); a right-click or a long
            // press only picks it
            const bool pickOnly = e.mods.isPopupMenu() || (e.source.isTouch() && e.getLengthOfMousePress() > 450);
            if (! pickOnly) fx.on[s] = ! fx.on[s].load();
            select (s);
            if (changed) changed();
            return;
        }
}

void FxPanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::paper);
    g.setColour (Theme::ink);
    g.drawRect (getLocalBounds().toFloat(), 1.5f);

    // the DAC
    g.setFont (Theme::mono (13.0f, true));
    g.drawText (title, 14, 8, 150, 18, juce::Justification::left);
    g.setFont (Theme::mono (10.0f));
    if (clockText)
    {
        // its clock: lit when it runs against the shared clock
        const auto t = clockText();
        const bool poly = t != "1:1";
        auto b = clockButton().toFloat();
        g.setColour (poly ? Theme::orange : juce::Colour (0xffe9e6df));
        g.fillRoundedRectangle (b, 4);
        g.setColour (Theme::ink);
        g.drawRoundedRectangle (b, 4, 1.2f);
        g.setColour (poly ? juce::Colours::white : Theme::ink);
        g.setFont (Theme::mono (11.0f, true));
        g.drawText ("CLK " + t, b.toNearestInt(), juce::Justification::centred);
        g.setFont (Theme::mono (10.0f));
    }
    else
    {
        g.setColour (Theme::ink.withAlpha (0.55f));
        g.drawText ("DAC", 170, 8, 58, 18, juce::Justification::right);
    }
    g.setColour (Theme::ink.withAlpha (0.55f));
    g.drawFittedText (FxChain::dacInfo (fx.dac.load()), 14, 62, 220, 24, juce::Justification::topLeft, 2);
    g.setColour (Theme::ink.withAlpha (0.15f));
    g.fillRect (240, 10, 1, getHeight() - 20);
    g.fillRect (838, 10, 1, getHeight() - 20);

    // the effect buttons, in the order they run
    for (int s = 0; s < FxChain::numSlots; ++s)
    {
        auto r = button (s).toFloat();
        const bool lit = fx.on[s].load(), sel = s == selected;
        g.setColour (Theme::ink.withAlpha (0.25f));
        g.fillRoundedRectangle (r.translated (0, 3), 6);
        g.setColour (lit ? Theme::orange : juce::Colour (0xffe9e6df));
        g.fillRoundedRectangle (lit ? r.translated (0, 1.5f) : r, 6);
        if (lit) r = r.translated (0, 1.5f);
        g.setColour (Theme::ink);
        g.drawRoundedRectangle (r, 6, sel ? 3.0f : 1.2f);
        // its lamp
        g.setColour (lit ? juce::Colour (0xfffff2d8) : Theme::ink.withAlpha (0.25f));
        g.fillEllipse (r.getX() + 8, r.getY() + 8, 7, 7);
        g.setColour (lit ? juce::Colours::white : Theme::ink);
        g.setFont (Theme::mono (12.0f, true));
        g.drawText (FxChain::slotName (s), r.withTrimmedTop (14).withHeight (22).toNearestInt(), juce::Justification::centred);
        if (FxChain::numTypes (s) > 0)
        {
            g.setFont (Theme::mono (9.0f));
            g.drawFittedText (FxChain::typeName (s, fx.type[s].load()), r.withTrimmedTop (36).withHeight (18).toNearestInt(), juce::Justification::centred, 1);
        }
        if (sel)
        {
            juce::Path tri;
            tri.addTriangle (r.getCentreX() - 5, r.getBottom() + 5, r.getCentreX() + 5, r.getBottom() + 5, r.getCentreX(), r.getBottom() + 1);
            g.setColour (Theme::ink);
            g.fillPath (tri);
        }
    }

    // CTRL 1-3: what they do for the picked effect, and the value while one turns
    const int t = fx.type[selected].load();
    for (int k = 0; k < 3; ++k)
    {
        auto b = knob[k].getBounds();
        g.setColour (Theme::ink);
        g.setFont (Theme::mono (10.0f, true));
        g.drawText (FxChain::ctrlName (selected, t, k), b.getX() - 14, b.getBottom() + 2, b.getWidth() + 28, 13, juce::Justification::centred);
        g.setFont (Theme::mono (9.0f));
        g.setColour (Theme::ink.withAlpha (knob[k].isMouseOverOrDragging() ? 1.0f : 0.5f));
        g.drawText (FxChain::ctrlValue (selected, t, k, (float) knob[k].getValue()), b.getX() - 16, b.getBottom() + 15, b.getWidth() + 32, 12, juce::Justification::centred);
    }
    g.setColour (Theme::ink.withAlpha (0.55f));
    g.setFont (Theme::mono (10.0f));
    g.drawText (juce::String ("CTRL: ") + FxChain::slotName (selected), 1078, 8, 150, 18, juce::Justification::left);
    if (FxChain::numTypes (selected) > 0)
        g.drawText ("TYPE", 1078, 62, 150, 14, juce::Justification::left);
    else
        g.drawFittedText ("CLICK A BUTTON TO PUNCH IT IN; RIGHT-CLICK TO EDIT ONLY", 1078, 36, 150, 40, juce::Justification::topLeft, 3);
}
