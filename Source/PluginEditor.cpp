#include "PluginEditor.h"
#include "Theme.h"

//==============================================================================
void SideList::paint (juce::Graphics& g)
{
    for (size_t i = 0; i < items.size(); ++i)
    {
        auto& it = items[i];
        auto r = juce::Rectangle<int> (0, (int) i * rowH, getWidth(), rowH);
        if (it.header)
        {
            g.setColour (Theme::grey);
            g.setFont (Theme::mono (10.0f));
            g.drawText (it.text, r.reduced (16, 0).withTrimmedTop (8), juce::Justification::centredLeft);
            g.setColour (Theme::ink);
            g.drawText (it.right, r.reduced (16, 0).withTrimmedTop (8), juce::Justification::centredRight);
            continue;
        }
        if (it.on)
        {
            g.setColour (it.dark ? Theme::ink : Theme::orange);
            g.fillRect (r);
        }
        g.setColour (it.on ? juce::Colours::white : Theme::ink);
        g.setFont (Theme::mono (13.0f));
        g.drawText (it.text, r.reduced (16, 0), juce::Justification::centredLeft, true);
        g.setColour (it.on ? juce::Colours::white : juce::Colour (0xff555555));
        g.setFont (Theme::mono (9.0f));
        g.drawText (it.right, r.reduced (16, 0), juce::Justification::centredRight);
    }
}

void SideList::mouseUp (const juce::MouseEvent& e)
{
    auto i = e.y / rowH;
    if (! juce::isPositiveAndBelow (i, (int) items.size()) || items[(size_t) i].header) return;
    if (e.mods.isPopupMenu()) { if (onRightClick) onRightClick (i); }
    else if (onClick) onClick (i);
}

//==============================================================================
FM1Editor::FM1Editor (FM1Processor& p) : juce::AudioProcessorEditor (p), proc (p), panel (p), hub (p)
{
    addAndMakeVisible (content);
    content.setSize (baseW, baseH);
    content.addAndMakeVisible (panel);
    content.addChildComponent (hub);
    content.addAndMakeVisible (sideView);
    sideView.setViewedComponent (&side, false);
    sideView.setScrollBarsShown (true, false);
    sideView.setScrollBarThickness (6);

    placePanel();
    hub.setBounds (232, 56, baseW - 232, baseH - 56 - 32);
    hub.onLoad = [this] (const juce::String& id) { play (id); showPage (false); };
    hub.onFiltersChanged = [this] { refreshSidebar(); };

    proc.library->addChangeListener (this);
    showPage (false);
    setSize (baseW, baseH);
    applyScale();
    startTimerHz (20);
}

FM1Editor::~FM1Editor()
{
    proc.library->removeChangeListener (this);
}

void FM1Editor::resized()
{
    content.setBounds (0, 0, contentW(), contentH());
}

void FM1Editor::placePanel()
{
    if (compact)
    {
        panel.setTopLeftPosition ((compactW - PanelComponent::width) / 2, 52);
        return;
    }
    // the FM-1 at whole pixels in the middle of the stage
    const int stageX = 230, stageW = baseW - 230, stageY = 56, stageH = baseH - 56 - 32;
    panel.setTopLeftPosition (stageX + (stageW - PanelComponent::width) / 2, stageY + (stageH - PanelComponent::height) / 2 - 14);
}

void FM1Editor::setCompact (bool c)
{
    if (c == compact) return;
    compact = c;
    if (compact && hubShown) showPage (false);
    sideView.setVisible (! compact);
    placePanel();
    content.setSize (contentW(), contentH());
    setSize (contentW(), contentH());
    content.repaint();
}

void FM1Editor::showFirmwareMenu()
{
    juce::PopupMenu m;
    auto& lib = *proc.library;
    const auto cur = proc.getFirmwareId();
    m.addSectionHeader ("LIBRARY");
    auto& inst = lib.getInstalled();
    for (int i = 0; i < inst.size(); ++i)
        m.addItem (1 + i, (lib.isFavorite (inst[i].id) ? juce::String::fromUTF8 ("\xe2\x98\x85 ") : juce::String()) + inst[i].name
                              + (inst[i].emulated ? "   (emulated)" : ""), true, inst[i].id == cur);
    m.addSeparator();
    m.addItem (10000, "Firmware Hub...");
    if (proc.getLoadError().isNotEmpty()) m.addItem (10001, "Why it stopped...");
    juce::Component::SafePointer<FM1Editor> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&content).withTargetScreenArea (content.localAreaToGlobal (firmwareArea())), [self] (int r)
    {
        if (self == nullptr || r == 0) return;
        auto& ins = self->proc.library->getInstalled();
        if (r == 10000)
        {
            if (self->onWantsRoom) self->onWantsRoom();
            if (self != nullptr) self->showPage (true);
        }
        else if (r == 10001) juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "FM-1 Native", self->proc.getLoadError());
        else if (juce::isPositiveAndBelow (r - 1, ins.size())) self->play (ins[r - 1].id);
    });
}

void FM1Editor::play (const juce::String& id)
{
    if (! proc.loadFirmware (id))
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "FM-1 Native", proc.getLoadError());
    refreshSidebar();
    content.repaint();
}

void FM1Editor::showPage (bool showHub)
{
    hubShown = showHub;
    hub.setVisible (showHub);
    panel.setVisible (! showHub);
    if (! showHub) panel.grabKeyboardFocus();
    refreshSidebar();
    content.repaint();
}

void FM1Editor::refreshSidebar()
{
    std::vector<SideList::Item> items;
    auto& lib = *proc.library;
    if (! hubShown)
    {
        items.push_back ({ "LIBRARY", juce::String (lib.getInstalled().size()), false, true });
        auto cur = proc.getFirmwareId();
        const auto star = juce::String::fromUTF8 ("\xe2\x98\x85 ");
        for (auto& i : lib.getInstalled())
            items.push_back ({ (lib.isFavorite (i.id) ? star : juce::String()) + i.name,
                               lib.hasUpdate (i.id) ? (i.emulated && lib.runsNatively (i.id) ? "NATIVE" : "UPDATE") : i.emulated ? "EMU" : juce::String(), i.id == cur });
        side.onClick = [this] (int row)
        {
            auto& inst = proc.library->getInstalled();
            if (juce::isPositiveAndBelow (row - 1, inst.size()))
                play (inst[row - 1].id);
        };
        side.onRightClick = [this] (int row)
        {
            auto& inst = proc.library->getInstalled();
            if (! juce::isPositiveAndBelow (row - 1, inst.size())) return;
            const auto id = inst[row - 1].id;
            juce::PopupMenu m;
            m.addItem (1, proc.library->isFavorite (id) ? "Remove from favorites" : "Add to favorites");
            m.addItem (2, "Play");
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&side), [this, id] (int r)
            {
                if (r == 1) proc.library->toggleFavorite (id);
                else if (r == 2) play (id);
            });
        };
        sideView.setBounds (0, 56 + 6, 228, baseH - 56 - 32 - 6 - 60);
    }
    else
    {
        using F = HubComponent::Filter;
        using S = HubComponent::Sort;
        const std::pair<const char*, F> filters[] = { { "all", F::all }, { "synth", F::synth }, { "drums", F::drums }, { "groove", F::groove },
                                                     { "other", F::other }, { "installed", F::installed }, { "updates", F::updates },
                                                     { "favorites", F::favorites } };
        items.push_back ({ "FILTER", {}, false, true });
        for (auto& f : filters)
            items.push_back ({ f.first, juce::String (hub.countFor (f.second)), hub.getFilter() == f.second });
        items.push_back ({ "SORT", {}, false, true });
        items.push_back ({ "newest", {}, hub.getSort() == S::newest, false, true });
        items.push_back ({ "most stars", {}, hub.getSort() == S::stars, false, true });
        items.push_back ({ "a-z", {}, hub.getSort() == S::name, false, true });
        side.onClick = [this] (int row)
        {
            const F fs[] = { F::all, F::synth, F::drums, F::groove, F::other, F::installed, F::updates, F::favorites };
            if (row >= 1 && row <= 8) hub.setFilter (fs[row - 1]);
            else if (row >= 10 && row <= 12) hub.setSort (row == 10 ? S::newest : row == 11 ? S::stars : S::name);
            refreshSidebar();
        };
        sideView.setBounds (0, 56 + 6, 228, baseH - 56 - 32 - 6);
    }
    // keep the list where it was (picking a firmware used to jump it back to the top)
    const auto pos = sideView.getViewPosition();
    side.setSize (sideView.getWidth() - (sideView.isVerticalScrollBarShown() ? 6 : 0), side.getHeight());
    side.setItems (std::move (items));
    sideView.setViewPosition (pos);
}

void FM1Editor::stepFirmware (int dir)
{
    auto& inst = proc.library->getInstalled();
    if (inst.isEmpty()) return;
    const auto cur = pendingId.isNotEmpty() ? pendingId : proc.getFirmwareId();
    int at = -1;
    for (int i = 0; i < inst.size(); ++i) if (inst[i].id == cur) at = i;
    const int next = juce::jlimit (0, inst.size() - 1, at < 0 ? 0 : at + dir);
    pendingId = inst[next].id;
    pendingTicks = 6;    // 300 ms after the last press
    // show it picked, and in view, at once
    if (! hubShown)
    {
        for (int i = 0; i < (int) side.items.size(); ++i) side.items[(size_t) i].on = (i == next + 1);
        side.repaint();
        const int y = (next + 1) * SideList::rowH, vh = sideView.getViewHeight();
        auto p = sideView.getViewPosition();
        if (y < p.y) sideView.setViewPosition (p.x, y);
        else if (y + SideList::rowH > p.y + vh) sideView.setViewPosition (p.x, y + SideList::rowH - vh);
    }
    content.repaint (0, 0, contentW(), 56);
}

bool FM1Editor::keyPressed (const juce::KeyPress& k)
{
    if (hubShown) return false;
    if (k == juce::KeyPress::upKey)   { stepFirmware (-1); return true; }
    if (k == juce::KeyPress::downKey) { stepFirmware (1); return true; }
    return false;
}

void FM1Editor::timerCallback()
{
    if (pendingTicks > 0 && --pendingTicks == 0 && pendingId.isNotEmpty())
    {
        const auto id = pendingId;
        pendingId = {};
        if (id != proc.getFirmwareId()) play (id);
        panel.grabKeyboardFocus();
    }
    if (const bool f = hasKeyboardFocus (true); f != wasFocused) { wasFocused = f; content.repaint(); }
    auto pk = proc.getPeak();
    meter = juce::jmax (pk, meter * 0.85f);
    if (auto m = proc.getMidiActivity(); m != lastMidi) { lastMidi = m; midiFlash = 4; }
    else if (midiFlash > 0) --midiFlash;
    content.repaint (0, 0, contentW(), 56);
    if (! compact) content.repaint (0, baseH - 32, baseW, 32);

    // the display's scale changed (moved to another screen, or the host scaled us)
    auto d = juce::Component::getApproximateScaleFactorForComponent (this);
    if (std::abs (d - displayScale) > 0.01) applyScale();
}

// Whole-number sizes for the FM-1's screen: the window is scaled so that one screen pixel is exactly
// k physical pixels on this display, whatever the display's own scaling (100%, 150%, Retina...).
void FM1Editor::applyScale()
{
    displayScale = juce::Component::getApproximateScaleFactorForComponent (this);
    if (displayScale <= 0.0) displayScale = 1.0;
    int k = proc.uiScaleStep.load();
    if (k <= 0) k = juce::jmax (1, juce::roundToInt (displayScale));
    const float s = fixedScale ? 1.0f : (float) (k / displayScale);
    content.setTransform (juce::AffineTransform::scale (s));
    setSize (juce::roundToInt (contentW() * s), juce::roundToInt (contentH() * s));
}

void FM1Editor::showScaleMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Screen pixel size");
    const int autoK = juce::jmax (1, juce::roundToInt (displayScale));
    m.addItem (100, "Automatic (x" + juce::String (autoK) + ")", true, proc.uiScaleStep.load() == 0);
    for (int k = 1; k <= 4; ++k)
    {
        const double s = k / displayScale;
        if (s < 0.7 || s > 2.6) continue;
        m.addItem (k, "x" + juce::String (k) + "  (" + juce::String (juce::roundToInt (fwScreenSize * k)) + " px screen)", true, proc.uiScaleStep.load() == k);
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
    {
        if (r == 0) return;
        proc.uiScaleStep.store (r == 100 ? 0 : r);
        applyScale();
    });
}

void FM1Editor::showControllerMenu()
{
    auto ins = juce::MidiInput::getAvailableDevices();
    juce::PopupMenu m;
    m.addSectionHeader ("This instance's controller");
    m.addItem (1, "None", true, ! proc.controller->isOpen());
    for (int i = 0; i < ins.size(); ++i)
    {
        auto nm = Controller::displayName (ins[i], ins);
        auto label = nm + (ins[i].name.containsIgnoreCase ("VIBE FM Link") ? "  (FM-1, full control + screen)" : juce::String());
        if (BeatStepPro::isBeatStepPro (ins[i].name))
            m.addItem (100 + i, nm + "  (automatic: FM-1 A and B companion)", false, false);
        else
            m.addItem (100 + i, label, true, proc.controller->getIdentifier() == ins[i].identifier);
    }
    if (ins.isEmpty()) m.addItem (2, "No MIDI devices found", false, false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&content), [this, ins] (int r)
    {
        if (r == 1) proc.controller->close();
        else if (r >= 100 && r - 100 < ins.size())
        {
            auto& d = ins.getReference (r - 100);
            if (! proc.controller->open (d.identifier, Controller::displayName (d, ins)))
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "FM-1 Native",
                                                        "Could not open " + d.name + ". Another app may be using it.");
        }
        content.repaint();
    });
}

void FM1Editor::showSideMenu()
{
    auto& bsp = *proc.beatstep;
    juce::PopupMenu m;
    m.addSectionHeader ("BeatStep Pro companion");
    m.addItem (1, "This is FM-1 A (sequencer 1, top row of knobs)", true, proc.getSide() == 0);
    m.addItem (2, "This is FM-1 B (sequencer 2, bottom row of knobs)", true, proc.getSide() == 1);
    m.addItem (6, "This is FM-1 C (the drum sequencer and the pads)", true, proc.getSide() == 2);
    m.addItem (5, proc.getSide() == 2 ? "Its pads and drum sequencer play this FM-1 as a drum machine (a key per pad, C4 to D#5)"
                                       : "Its pads and drum sequencer play this FM-1 (bottom row C to C, top row the sharps)",
               true, bsp.getPadSide() == proc.getSide());
    m.addSeparator();
    m.addItem (3, bsp.getTeachStep() >= 0 ? "Stop teaching" : "Teach its knobs: turn knobs 1 to 16 in order (once)");
    m.addItem (4, "Its knobs: Arturia's factory CCs");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&content), [this] (int r)
    {
        auto& b = *proc.beatstep;
        if (r == 1 || r == 2) proc.setSide (r - 1);
        else if (r == 6) proc.setSide (2);
        else if (r == 3) { if (b.getTeachStep() >= 0) b.cancelTeach(); else b.teach(); }
        else if (r == 4) b.resetKnobs();
        else if (r == 5) b.setPadSide (proc.getSide());
        content.repaint();
    });
}

void FM1Editor::showChannelMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Host MIDI channel");
    m.addItem (100, "All channels", true, proc.getChannel() == 0);
    for (int c = 1; c <= 16; ++c)
        m.addItem (c, "Channel " + juce::String (c), true, proc.getChannel() == c);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&content), [this] (int r)
    {
        if (r == 0) return;
        if (auto* p = proc.params.getParameter ("channel"))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) (r == 100 ? 0 : r)));
        content.repaint();
    });
}

//==============================================================================
void FM1Editor::Content::paint (juce::Graphics& g)
{
    auto& p = ed.proc;
    const int W = baseW, H = baseH;
    g.fillAll (Theme::paper);
    if (ed.compact) { paintCompact (g); return; }

    // top bar
    g.setColour (Theme::orange);
    g.fillEllipse (20, 21, 14, 14);
    g.setColour (Theme::ink);
    g.setFont (Theme::sans (22.0f, true));
    g.drawText ("FM-1", 42, 12, 70, 32, juce::Justification::centredLeft);
    g.setColour (Theme::orange);
    g.setFont (Theme::sans (22.0f));
    g.drawText ("native", 103, 12, 90, 32, juce::Justification::centredLeft);

    auto nav = [&] (juce::Rectangle<int> r, const char* t, bool on)
    {
        if (on) { g.setColour (Theme::ink); g.fillRect (r); }
        g.setColour (Theme::ink);
        g.drawRect (r.toFloat(), 1.5f);
        g.setColour (on ? Theme::paper : Theme::ink);
        g.setFont (Theme::mono (12.0f));
        g.drawText (t, r, juce::Justification::centred);
    };
    nav (ed.navPlay(), "PLAY", ! ed.hubShown);
    nav (ed.navHub(), "FIRMWARE HUB", ed.hubShown);
    if (! ed.hubShown)
    {
        auto la = ed.learnArea();
        const bool on = ed.panel.learnMode;
        if (on) { g.setColour (Theme::orange); g.fillRect (la); }
        g.setColour (on ? Theme::orange : Theme::ink);
        g.drawRect (la.toFloat(), 1.5f);
        g.setColour (on ? juce::Colours::white : Theme::ink);
        g.setFont (Theme::mono (12.0f));
        g.drawText ("MIDI LEARN", la, juce::Justification::centred);
    }

    g.setFont (Theme::mono (11.0f));
    g.setColour (ed.midiFlash > 0 ? Theme::orange : Theme::rule);
    g.fillEllipse (513.0f, 24, 8, 8);

    // which FM-1 this is for the BeatStep Pro: A or B (click to swap); the dot is lit while it's plugged in
    {
        auto sa = ed.sideArea();
        const bool bsp = p.beatstep->isConnected();
        g.setColour (Theme::ink);
        g.drawRect (sa.toFloat(), 1.5f);
        g.setColour (bsp ? Theme::orange : Theme::rule);
        g.fillEllipse ((float) sa.getX() + 8, (float) sa.getCentreY() - 3, 6, 6);
        g.setColour (Theme::ink);
        g.drawText (juce::String ("FM-1 ") + juce::String::charToString ((juce::juce_wchar) ('A' + p.getSide())), sa.withTrimmedLeft (14), juce::Justification::centred);
    }

    // this instance's own controller (an FM-1 with VIBE FM Link...), and its MIDI channel
    auto ca = ed.controllerArea();
    auto& ctl = *p.controller;
    g.setColour (Theme::ink);
    g.drawRect (ca.toFloat(), 1.5f);
    juce::String cname = ctl.getName().isEmpty() ? juce::String ("NO CONTROLLER")
                       : ctl.getName().toUpperCase() + (ctl.isOpen() ? (ctl.isMirroring() ? juce::String::fromUTF8 (" \xc2\xb7 SCREEN") : juce::String()) : juce::String (" (OFF)"));
    g.setColour (ctl.isOpen() ? Theme::ink : Theme::grey);
    g.drawText (cname, ca.reduced (8, 0), juce::Justification::centredLeft, true);
    auto cha = ed.channelArea();
    g.setColour (Theme::ink);
    g.drawRect (cha.toFloat(), 1.5f);
    g.drawText ("CH " + (p.getChannel() == 0 ? juce::String ("ALL") : juce::String (p.getChannel())), cha, juce::Justification::centred);

    const bool sync = p.params.getRawParameterValue ("sync")->load() > 0.5f;
    auto sa = ed.syncArea();
    g.setColour (Theme::grey);
    g.drawText ("SYNC", sa.removeFromLeft (40), juce::Justification::centredLeft);
    g.setColour (sync ? Theme::ink : Theme::grey);
    // the host's tempo, else the BeatStep Pro's while it sends clock
    juce::String tempo = juce::String (p.getHostBpm(), 2) + (p.isHostPlaying() ? " >" : "");
    if (! p.isHostPlaying())
        if (const double b = p.beatstep->getBpm(); b > 0.0)
            tempo = juce::String (b, 1) + (p.beatstep->isRunning() ? " > BSP" : " BSP");
    g.drawText (sync ? tempo : juce::String ("OFF"), sa, juce::Justification::centredLeft);

    auto sc = ed.scaleArea();
    g.setColour (Theme::ink);
    g.drawRect (sc.toFloat(), 1.5f);
    const int k = p.uiScaleStep.load() > 0 ? p.uiScaleStep.load() : juce::jmax (1, juce::roundToInt (ed.displayScale));
    g.drawText ("x" + juce::String (k), sc, juce::Justification::centred);

    // meter
    const int bars = 14;
    const int lit = juce::roundToInt (juce::jlimit (0.0f, 1.0f, std::sqrt (ed.meter)) * bars);
    for (int i = 0; i < bars; ++i)
    {
        g.setColour (i >= lit ? Theme::rule : i >= 10 ? Theme::orange : Theme::ink);
        g.fillRect (W - 102 + i * 6, 22, 4, 12);
    }
    g.setColour (Theme::ink);
    g.fillRect (0, 54, W, 2);

    // sidebar
    g.fillRect (228, 56, 2, H - 56 - 32);
    if (! ed.hubShown)
    {
        auto b = ed.hubButton();
        g.setColour (Theme::ink);
        g.fillRect (b);
        auto ups = p.library->countUpdates();
        juce::AttributedString as;
        as.append ("+ FIRMWARE HUB", Theme::mono (12.0f), Theme::paper);
        if (ups > 0) as.append (juce::String::fromUTF8 (" \xc2\xb7 ") + juce::String (ups) + " UPD", Theme::mono (12.0f), Theme::orange);
        as.setJustification (juce::Justification::centred);
        as.draw (g, b.toFloat());

        // under the FM-1: what the four knobs do in the host
        g.setFont (Theme::mono (10.0f));
        const int y = ed.panel.getBottom() + 18;
        if (p.beatstep->isConnected())
        {
            // the BeatStep Pro companion: what plays and turns this FM-1
            const bool a = p.getSide() == 0;
            const juce::String row = a ? "TOP ROW" : "BOTTOM ROW";
            const auto dot = juce::String::fromUTF8 ("  \xc2\xb7  ");
            g.setColour (Theme::orange);
            g.fillEllipse (260.0f, y + 6.0f, 8, 8);
            g.setColour (Theme::ink);
            if (p.getSide() == 2)
                g.drawText ("BEATSTEP PRO" + dot + "FM-1 C" + dot + (p.beatstep->getPadSide() == 2 ? "THE DRUM SEQUENCER AND PADS PLAY IT, A KEY PER PAD (C4 TO D#5)" : "PADS ARE ON ANOTHER FM-1 (SIDE MENU)"),
                            276, y, W - 300, 20, juce::Justification::centredLeft, true);
            else
                g.drawText ("BEATSTEP PRO" + dot + "FM-1 " + (a ? "A" : "B") + dot + "SEQ " + (a ? "1" : "2") + " PLAYS IT" + dot
                                + row + " KNOBS (CONTROL MODE): KNOB1-4, SELECT, ALGORITHM, PRESETS, MASTER",
                            276, y, W - 300, 20, juce::Justification::centredLeft, true);
        }
        else
        for (int i = 0; i < 4; ++i)
        {
            const int cx = 230 + (W - 230) / 2 - 330 + i * 170;
            g.setColour (Theme::ink);
            g.drawEllipse ((float) cx, (float) y, 20, 20, 2.0f);
            const float v = p.params.getRawParameterValue ("knob" + juce::String (i + 1))->load();
            const float a = juce::jmap (v, -2.4f, 2.4f);
            g.setColour (Theme::orange);
            g.drawLine (cx + 10.0f, y + 10.0f, cx + 10.0f + 7.0f * std::sin (a), y + 10.0f - 7.0f * std::cos (a), 2.0f);
            g.setColour (Theme::grey);
            g.drawText ("KNOB" + juce::String (i + 1) + " = HOST KNOB " + juce::String (i + 1), cx + 28, y, 150, 20, juce::Justification::centredLeft);
        }
        if (p.getFirmwareId().isEmpty() || p.getLoadError().isNotEmpty())
        {
            g.setColour (Theme::ink);
            g.setFont (Theme::mono (12.0f));
            auto msg = p.getLoadError().isNotEmpty() ? p.getLoadError()
                                                      : juce::String ("No firmware installed yet. Open the Firmware Hub to get one.");
            g.drawFittedText (msg, juce::Rectangle<int> (260, ed.panel.getY() - 40, W - 290, 30), juce::Justification::centred, 2);
        }
    }

    // bottom bar
    g.setColour (Theme::ink);
    g.fillRect (0, H - 32, W, 2);
    g.setFont (Theme::mono (11.0f));
    auto id = p.getFirmwareId();
    juce::String left = "NO FIRMWARE";
    if (auto* inst = p.library->findInstalled (id))
        left = (inst->name + (inst->version.isNotEmpty() ? " " + inst->version : juce::String()) + juce::String::fromUTF8 (p.isEmulated() ? " · EMULATED" : " · NATIVE")).toUpperCase();
    g.setColour (id.isNotEmpty() ? Theme::orange : Theme::rule);
    g.fillEllipse (20, (float) H - 20, 8, 8);
    g.setColour (Theme::grey);
    g.drawText (left, 34, H - 30, 420, 28, juce::Justification::centredLeft, true);
    juce::String hint = ed.hubShown ? juce::String::fromUTF8 ("INSTALLS STRAIGHT INTO THE PLUGIN · NO RESTART")
                                    : juce::String::fromUTF8 ("KEYS A-; PLAY NOTES · SAVES WITH YOUR SET");
    if (! ed.hubShown && ed.panel.learnMode)
        hint = p.getLearnTarget() >= 0 ? "NOW MOVE A KNOB ON YOUR CONTROLLER" : "CLICK A KNOB ON THE FM-1, THEN MOVE A CONTROLLER KNOB";
    else if (p.beatstep->isConnected() && p.beatstep->getLastMessage() != 0)
    {
        // what the BeatStep Pro sent last: shows at once whether its knobs and pads arrive
        const auto lm = p.beatstep->getLastMessage();
        const int st = (int) (lm >> 16), d1 = (int) ((lm >> 8) & 127), d2 = (int) (lm & 127);
        hint = "BEATSTEP: " + ((st & 0xF0) == 0xB0 ? "CC " + juce::String (d1) + " = " + juce::String (d2)
                             : (st & 0xF0) == 0x90 ? "NOTE " + juce::String (d1) : (st & 0xF0) == 0x80 ? "NOTE OFF " + juce::String (d1)
                             : "MIDI " + juce::String::toHexString (st)) + " CH" + juce::String ((st & 15) + 1);
    }
    if (const int t = p.beatstep->getTeachStep(); t >= 0)
        hint = "BEATSTEP: TURN KNOB " + juce::String (t + 1) + " OF 16 (" + (t < 8 ? "TOP" : "BOTTOM") + " ROW, LEFT TO RIGHT)";
    g.drawText (hint, 460, H - 30, 420, 28, juce::Justification::centredLeft);
    // the last MIDI the host sent this instance: shows whether a controller's knobs arrive at all
    if (auto lm = p.getLastMidi())
    {
        const int st = (int) (lm >> 16), d1 = (int) ((lm >> 8) & 127), d2 = (int) (lm & 127), ch = (st & 15) + 1;
        juce::String what = (st & 0xF0) == 0xB0 ? "CC " + juce::String (d1) + " = " + juce::String (d2)
                          : (st & 0xF0) == 0x90 ? "NOTE " + juce::String (d1)
                          : (st & 0xF0) == 0x80 ? "NOTE OFF " + juce::String (d1)
                          : (st & 0xF0) == 0xE0 ? juce::String ("PITCH BEND") : "MIDI " + juce::String::toHexString (st);
        g.setColour (ed.midiFlash > 0 ? Theme::orange : Theme::grey);
        g.drawText ("IN: " + what + " CH" + juce::String (ch), W - 400, H - 30, 250, 28, juce::Justification::centredRight);
    }
    g.setColour (Theme::ink);
    g.drawText ("CPU " + juce::String (juce::roundToInt (p.getCpu() * 100.0f)).paddedLeft ('0', 2) + "%", W - 140, H - 30, 120, 28, juce::Justification::centredRight);
}

// the header of the app's several-FM-1s view: bigger type, and only what's needed there
void FM1Editor::Content::paintCompact (juce::Graphics& g)
{
    auto& p = ed.proc;
    const int W = compactW;
    auto box = [&] (juce::Rectangle<int> r, const juce::String& t, bool on, juce::Colour fill, juce::Justification j = juce::Justification::centred)
    {
        if (on) { g.setColour (fill); g.fillRect (r); }
        g.setColour (on ? fill : Theme::ink);
        g.drawRect (r.toFloat(), 1.5f);
        g.setColour (on ? juce::Colours::white : Theme::ink);
        g.setFont (Theme::mono (14.0f, true));
        g.drawText (t, j == juce::Justification::centred ? r : r.reduced (10, 0), j, true);
    };

    // the firmware playing: click for the library and the Hub
    {
        auto fa = ed.firmwareArea();
        const auto id = p.getFirmwareId();
        const bool stopped = p.getLoadError().isNotEmpty();
        juce::String name = "NO FIRMWARE";
        if (auto* inst = p.library->findInstalled (ed.pendingId.isNotEmpty() ? ed.pendingId : id)) name = inst->name.toUpperCase();
        if (stopped && ed.pendingId.isEmpty()) name << " (STOPPED)";
        box (fa, name, stopped, Theme::orange, juce::Justification::centredLeft);
        juce::Path tri;
        const float x = (float) fa.getRight() - 16, y = (float) fa.getCentreY();
        tri.addTriangle (x - 5, y - 3, x + 5, y - 3, x, y + 3);
        g.setColour (stopped ? juce::Colours::white : Theme::ink);
        g.fillPath (tri);
    }
    box (ed.learnArea(), "MIDI LEARN", ed.panel.learnMode, Theme::orange);
    g.setColour (ed.midiFlash > 0 ? Theme::orange : Theme::rule);
    g.fillEllipse ((float) ed.learnArea().getRight() + 5, 21, 8, 8);
    {
        auto sa = ed.sideArea();
        box (sa, juce::String ("FM-1 ") + juce::String::charToString ((juce::juce_wchar) ('A' + p.getSide())), false, Theme::ink);
        g.setColour (p.beatstep->isConnected() ? Theme::orange : Theme::rule);
        g.fillEllipse ((float) sa.getX() + 7, (float) sa.getCentreY() - 3, 6, 6);
    }
    {
        auto& ctl = *p.controller;
        juce::String cname = ctl.getName().isEmpty() ? juce::String ("NO CONTROLLER") : ctl.getName().toUpperCase() + (ctl.isOpen() ? juce::String() : juce::String (" (OFF)"));
        box (ed.controllerArea(), cname, false, Theme::ink, juce::Justification::centredLeft);
    }
    box (ed.channelArea(), "CH " + (p.getChannel() == 0 ? juce::String ("ALL") : juce::String (p.getChannel())), false, Theme::ink);

    // meter
    const int bars = 14;
    const int lit = juce::roundToInt (juce::jlimit (0.0f, 1.0f, std::sqrt (ed.meter)) * bars);
    for (int i = 0; i < bars; ++i)
    {
        g.setColour (i >= lit ? Theme::rule : i >= 10 ? Theme::orange : Theme::ink);
        g.fillRect (W - 112 + i * 7, 16, 5, 18);
    }
    g.setColour (Theme::ink);
    g.fillRect (0, 48, W, 2);
    // the one the keyboard plays (and whose firmware up and down change): an orange frame
    const bool focused = ed.hasKeyboardFocus (true);
    g.setColour (focused ? Theme::orange : Theme::ink);
    g.drawRect (getLocalBounds().toFloat(), focused ? 4.0f : 1.5f);
}

void FM1Editor::Content::mouseUp (const juce::MouseEvent& e)
{
    auto pos = e.getPosition();
    if (ed.firmwareArea().contains (pos)) ed.showFirmwareMenu();
    else if (ed.navPlay().contains (pos)) ed.showPage (false);
    else if (ed.navHub().contains (pos)) ed.showPage (true);
    else if (ed.scaleArea().contains (pos)) { if (! ed.fixedScale) ed.showScaleMenu(); }
    else if (ed.controllerArea().contains (pos)) ed.showControllerMenu();
    else if (! ed.hubShown && ed.learnArea().contains (pos))
    {
        ed.panel.learnMode = ! ed.panel.learnMode;
        if (! ed.panel.learnMode) ed.proc.learnCc (-1);
        ed.panel.repaint();
        repaint();
    }
    else if (ed.channelArea().contains (pos)) ed.showChannelMenu();
    else if (ed.sideArea().contains (pos)) ed.showSideMenu();
    else if (ed.syncArea().contains (pos))
    {
        auto* s = ed.proc.params.getParameter ("sync");
        s->setValueNotifyingHost (s->getValue() > 0.5f ? 0.0f : 1.0f);
        repaint();
    }
    else if (! ed.hubShown && ed.hubButton().contains (pos)) ed.showPage (true);
}
