#include "TapePanel.h"
#include "Theme.h"
#include "BinaryData.h"

namespace
{
    // a portastudio's warm grey, white legends, black knobs and fader caps
    const juce::Colour panel { 0xff9c988f }, panelHi { 0xffa9a59c }, groove { 0xff7b7770 }, legend { 0xfff8f6f1 };
    const juce::Colour well { 0xff4e4b46 }, slot { 0xff0e0e0e }, darkText { 0xff2b2926 }, peach { 0xfff2a58c }, pink { 0xffeaa2b4 };
    const juce::Colour recRed { 0xffe0362a }, ledGreen { 0xff4fd06a }, ledYellow { 0xfff0c838 }, ledOrange { 0xffff7a2e };
    const juce::Colour cream { 0xffe9e3d3 }, dim { 0xff5e5a54 };

    juce::Font label (float size, bool bold = false) { return juce::Font (juce::FontOptions ("Helvetica", size, bold ? juce::Font::bold : juce::Font::plain)).withExtraKerningFactor (0.04f); }

    // black knob on a skirt, a coloured pointer line, white ticks round it on the panel
    struct DeckKnob : public juce::LookAndFeel_V4
    {
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
            const float d = juce::jmin (r.getWidth(), r.getHeight());
            const auto c = r.getCentre();
            const float R = d * 0.5f;
            g.setColour (legend.withAlpha (0.9f));
            for (int i = 0; i <= 10; ++i)
            {
                const float a = a0 + (a1 - a0) * (float) i / 10.0f;
                const float r0 = R * 0.84f, r1 = (i == 0 || i == 5 || i == 10) ? R * 1.0f : R * 0.95f;
                g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), 1.1f);
            }
            // skirt, with a soft shadow under it
            auto skirt = juce::Rectangle<float> (R * 1.5f, R * 1.5f).withCentre (c);
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            g.fillEllipse (skirt.translated (0.8f, 2.5f).expanded (1.0f));
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3a3a), skirt.getX(), skirt.getY(), juce::Colour (0xff050505), skirt.getRight(), skirt.getBottom(), false));
            g.fillEllipse (skirt);
            // the cap: a little smaller, lit from the top left, a fine knurl round its edge
            auto cap = skirt.reduced (R * 0.16f).translated (0, -R * 0.06f);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4a4a), cap.getX(), cap.getY(), juce::Colour (0xff121212), cap.getCentreX(), cap.getBottom(), false));
            g.fillEllipse (cap);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.drawEllipse (cap.reduced (0.6f), 1.0f);
            const float to = a0 + pos * (a1 - a0);
            const juce::Colour pointer = s.getProperties().getWithDefault ("pointer", "white") == juce::var ("peach") ? peach
                                       : s.getProperties().getWithDefault ("pointer", "white") == juce::var ("pink") ? pink : legend;
            const auto cc = cap.getCentre();
            const float pr = cap.getWidth() * 0.5f;
            g.setColour (pointer);
            g.drawLine (cc.x + pr * 0.15f * std::sin (to), cc.y - pr * 0.15f * std::cos (to), cc.x + pr * 0.95f * std::sin (to), cc.y - pr * 0.95f * std::cos (to), 2.2f);
        }
    };

    // the long-throw fader's slot and its ribbed black cap with the line across
    struct DeckFader : public juce::LookAndFeel_V4
    {
        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&) override
        {
            const float cx = (float) x + (float) w * 0.5f;
            g.setColour (slot);
            g.fillRect (cx - 7.0f, (float) y + 6.0f, 14.0f, (float) h - 12.0f);
            g.setColour (juce::Colours::black);
            g.fillRect (cx - 3.0f, (float) y + 8.0f, 6.0f, (float) h - 16.0f);
            auto cap = juce::Rectangle<float> (36, 46).withCentre ({ cx, pos });
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (cap.translated (1, 4), 3);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3c3c3c), 0, cap.getY(), juce::Colour (0xff111111), 0, cap.getBottom(), false));
            g.fillRoundedRectangle (cap, 3);
            for (int i = 0; i < 4; ++i)
            {
                const float yy = cap.getY() + 5.0f + (float) i * 5.0f;
                g.setColour (juce::Colours::black);
                g.fillRect (cap.getX() + 2, yy, cap.getWidth() - 4, 1.5f);
                g.setColour (juce::Colours::white.withAlpha (0.12f));
                g.fillRect (cap.getX() + 2, yy + 1.5f, cap.getWidth() - 4, 1.0f);
            }
            g.setColour (peach);
            g.fillRect (cap.getX() + 1, cap.getCentreY() + 4.0f, cap.getWidth() - 2, 2.2f);
        }
        int getSliderThumbRadius (juce::Slider&) override { return 23; }
    };
}

TapePanel::TapePanel (FourTrack& t) : tape (t)
{
    knobLook = std::make_unique<DeckKnob>();
    faderLook = std::make_unique<DeckFader>();
    for (int i = 0; i < FourTrack::numTracks; ++i)
    {
        auto& k = strips[(size_t) i];
        auto setup = [&] (juce::Slider& s, double lo, double hi, double v, double def, const char* tip, std::function<void (double)> set, bool fader)
        {
            s.setSliderStyle (fader ? juce::Slider::LinearVertical : juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s.setRange (lo, hi, 0.0);
            s.setValue (v, juce::dontSendNotification);
            s.setDoubleClickReturnValue (true, def);
            s.setTooltip (tip);
            s.setLookAndFeel (fader ? faderLook.get() : knobLook.get());
            s.onValueChange = [&s, set] { set (s.getValue()); };
            addAndMakeVisible (s);
        };
        setup (k.trim, -12, 12, tape.getTrim (i), 0, "TRIM: level into the tape", [this, i] (double v) { tape.setTrim (i, (float) v); }, false);
        k.trim.getProperties().set ("pointer", "pink");
        for (auto* eq : { &k.hi, &k.mid, &k.low }) eq->getProperties().set ("pointer", "peach");
        setup (k.hi,  -12, 12, tape.getEq (i, FourTrack::high), 0, "HI (5 kHz)",   [this, i] (double v) { tape.setEq (i, FourTrack::high, (float) v); }, false);
        setup (k.mid, -12, 12, tape.getEq (i, FourTrack::mid),  0, "MID (1.2 kHz)", [this, i] (double v) { tape.setEq (i, FourTrack::mid, (float) v); }, false);
        setup (k.low, -12, 12, tape.getEq (i, FourTrack::low),  0, "LOW (200 Hz)",  [this, i] (double v) { tape.setEq (i, FourTrack::low, (float) v); }, false);
        setup (k.pan, -1, 1, tape.getPan (i), 0, "PAN", [this, i] (double v) { tape.setPan (i, (float) v); }, false);
        setup (k.vol, 0, 1.25, tape.getLevel (i), 0.8, "LEVEL", [this, i] (double v) { tape.setLevel (i, (float) v); }, true);
    }
    auto transport = [this] (juce::Slider& sl, std::atomic<float>& v, double def, const char* tip, double lo = 0.0, double hi = 1.0)
    {
        sl.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        sl.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        sl.setRange (lo, hi, 0.0);
        sl.setValue (v.load(), juce::dontSendNotification);
        sl.setDoubleClickReturnValue (true, def);
        sl.setTooltip (tip);
        sl.setLookAndFeel (knobLook.get());
        sl.getProperties().set ("pointer", "peach");
        sl.onValueChange = [&sl, &v] { v = (float) sl.getValue(); };
        addAndMakeVisible (sl);
    };
    transport (wowKnob, tape.wow, 0.2, "WOW: slow pitch drift of the tape");
    transport (flutterKnob, tape.flutter, 0.2, "FLUTTER: fast pitch wobble");
    transport (hissKnob, tape.hiss, 0.1, "HISS: tape noise while it plays");
    transport (pitchKnob, tape.pitch, 0.0, "PITCH: shifts the pitch and keeps the timing, -12 to +12 semitones (double-click for 0)", -12.0, 12.0);
    transport (speedKnob, tape.speed, 0.0, "SPEED: runs the tape slower or faster, so pitch and tempo move together, x0.5 to x2 (double-click for normal)", -12.0, 12.0);
    speedKnob.onDragEnd = [this] { if (std::abs (speedKnob.getValue()) < 0.35) speedKnob.setValue (0.0); };
    transport (satKnob, tape.saturation, 0.0, "SATURATION: drive the tape for warmth and soft clipping");
    pitchKnob.onDragEnd = [this] { if (std::abs (pitchKnob.getValue()) < 0.35) pitchKnob.setValue (0.0); };
    cassetteImage = juce::ImageCache::getFromMemory (BinaryData::cassette_png, BinaryData::cassette_pngSize);
    marker = juce::Typeface::createSystemTypefaceFor (BinaryData::NothingYouCouldDo_ttf, BinaryData::NothingYouCouldDo_ttfSize);
    // the title, written on the label: click it to change it
    titleEditor.setMultiLine (false);
    titleEditor.setInputRestrictions (40);
    titleEditor.setJustification (juce::Justification::centredLeft);
    titleEditor.setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xffece6d6));
    titleEditor.setColour (juce::TextEditor::textColourId, juce::Colour (0xff1c2860));
    titleEditor.setColour (juce::TextEditor::outlineColourId, Theme::orange);
    titleEditor.setColour (juce::TextEditor::focusedOutlineColourId, Theme::orange);
    titleEditor.setColour (juce::TextEditor::highlightColourId, Theme::orange.withAlpha (0.35f));
    titleEditor.setColour (juce::CaretComponent::caretColourId, juce::Colour (0xff1c2860));
    titleEditor.setTextToShowWhenEmpty ("write a title", juce::Colour (0x801c2860));
    titleEditor.onReturnKey = [this] { commitTitle(); };
    titleEditor.onFocusLost = [this] { commitTitle(); };
    titleEditor.onEscapeKey = [this] { titleEditor.setText (title, false); commitTitle(); };
    addChildComponent (titleEditor);
    setSize (baseW, baseH);
    setWantsKeyboardFocus (true);
    for (auto* s : allSliders()) s->addMouseListener (this, false);
    startTimerHz (30);
}

std::vector<juce::Slider*> TapePanel::allSliders()
{
    std::vector<juce::Slider*> v;
    for (auto& k : strips)
        for (auto* s : { &k.trim, &k.hi, &k.mid, &k.low, &k.pan, &k.vol }) v.push_back (s);
    for (auto* s : { &wowKnob, &flutterKnob, &hissKnob, &pitchKnob, &satKnob, &speedKnob }) v.push_back (s);
    return v;
}

bool TapePanel::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::escapeKey && selected != nullptr) { selected = nullptr; repaint(); return true; }
    const bool up = k.getKeyCode() == juce::KeyPress::upKey, down = k.getKeyCode() == juce::KeyPress::downKey;
    if (selected == nullptr || ! (up || down)) return false;
    // a hundredth of the range a press (shift: a thousandth); holding the key repeats it
    const auto range = selected->getRange();
    const double step = range.getLength() / (k.getModifiers().isShiftDown() ? 1000.0 : 100.0);
    selected->setValue (range.clipValue (selected->getValue() + (up ? step : -step)), juce::sendNotificationSync);
    return true;
}

void TapePanel::paintOverChildren (juce::Graphics& g)
{
    if (selected == nullptr || ! selected->isVisible()) return;
    auto b = selected->getBounds().toFloat().expanded (5);
    g.setColour (Theme::orange);
    if (selected->getSliderStyle() == juce::Slider::LinearVertical) g.drawRoundedRectangle (b, 6, 2.5f);
    else
    {
        const float d = juce::jmin (b.getWidth(), b.getHeight());
        g.drawEllipse (b.withSizeKeepingCentre (d, d), 2.5f);
    }
}

void TapePanel::scrubTo (int x)
{
    auto w = waveArea();
    const double rate = tape.getRate();
    const auto span = juce::jmax (tape.getLongest(), (juce::int64) (30.0 * rate));
    tape.locate ((juce::int64) (juce::jlimit (0.0, 1.0, (x - w.getX()) / (double) w.getWidth()) * (double) span));
}

TapePanel::~TapePanel()
{
    for (auto& k : strips)
        for (auto* s : { &k.trim, &k.hi, &k.mid, &k.low, &k.pan, &k.vol })
            s->setLookAndFeel (nullptr);
    for (auto* s : { &wowKnob, &flutterKnob, &hissKnob, &pitchKnob, &satKnob, &speedKnob }) s->setLookAndFeel (nullptr);
}

void TapePanel::resized()
{
    for (int t = 0; t < FourTrack::numTracks; ++t)
    {
        auto s = strip (t);
        auto& k = strips[(size_t) t];
        k.trim.setBounds (s.getX() + 14, s.getY() + 24, 50, 50);
        int y = s.getY() + 194;
        for (auto* sl : { &k.hi, &k.mid, &k.low, &k.pan })
        {
            sl->setBounds (s.getX() + 28, y, 46, 46);
            y += 63;
        }
        auto fw = faderWell (t);
        k.vol.setBounds (fw.getX() + 30, fw.getY() + 6, 44, fw.getHeight() - 12);
    }
    auto m = masterArea();
    // two columns: WOW / FLUTTER, PITCH / SATURATION, HISS / SPEED
    juce::Slider* order[] = { &wowKnob, &flutterKnob, &pitchKnob, &satKnob, &hissKnob, &speedKnob };
    for (int i = 0; i < 6; ++i)
        order[i]->setBounds (m.getX() + 146 + (i % 2) * 60, m.getY() + 196 + (i / 2) * 66, 40, 40);
}

void TapePanel::timerCallback()
{
    tape.maintain();
    if (followBsp && externalBpm)
        if (const double b = externalBpm(); b > 0.0) tape.clickBpm = std::round (b * 10.0) / 10.0;
    for (int t = 0; t < FourTrack::numTracks; ++t)
        meter[t] = juce::jmax (tape.takePeak (t), meter[t] * 0.86f);
    for (int c = 0; c < 2; ++c)
        master[c] = juce::jmax (tape.outPeak[c].exchange (0.0f), master[c] * 0.86f);
    if (tape.isPlaying() && tape.countInBeat() == 0) reelAngle += 0.11f;
    // a pass just recorded: into the takes library
    const bool rec = tape.isRecording();
    if (rec) discarded = false;     // new recording: a quit without an answer saves it again
    if (rec)
        for (int t = 0; t < FourTrack::numTracks; ++t)
            if (tape.isArmed (t)) recordedMask |= 1 << t;
    if (wasRecording && ! rec)
    {
        for (int t = 0; t < FourTrack::numTracks; ++t)
            if ((recordedMask >> t) & 1) archive (t, "take");
        recordedMask = 0;
    }
    wasRecording = rec;
    if (isShowing()) repaint();
}

//==============================================================================
void TapePanel::paint (juce::Graphics& g)
{
    // the whole console in warm grey, the channels set in with a groove between them
    g.fillAll (juce::Colour (0xff3a3835));
    auto all = getLocalBounds().toFloat().reduced (8);
    g.setGradientFill (juce::ColourGradient (panelHi, 0, all.getY(), panel, 0, all.getBottom(), false));
    g.fillRoundedRectangle (all, 14);
    drawDeck (g);
    for (int t = 0; t < FourTrack::numTracks; ++t) drawStrip (g, t);

    // master: the stereo output, the tracks' lengths and the deck's messages
    auto m = masterArea().toFloat();
    g.setColour (groove);
    g.fillRect (m.getX() - 6, m.getY(), 2.0f, m.getHeight());
    g.setColour (legend.withAlpha (0.5f));
    g.fillRect (m.getX() - 4, m.getY(), 1.0f, m.getHeight());
    g.setColour (legend);
    g.setFont (label (15, true));
    g.drawText ("MASTER", (int) m.getX() + 12, (int) m.getY() + 6, 120, 20, juce::Justification::left);
    g.setFont (label (10, true));
    g.drawText ("L", (int) m.getX() + 52, (int) m.getY() + 36, 20, 12, juce::Justification::centred);
    g.drawText ("R", (int) m.getX() + 92, (int) m.getY() + 36, 20, 12, juce::Justification::centred);
    auto mw = juce::Rectangle<float> (m.getX() + 40, m.getY() + 50, 84, 360);
    g.setColour (well);
    g.fillRoundedRectangle (mw, 4);
    g.setColour (juce::Colours::black.withAlpha (0.35f));
    g.drawRoundedRectangle (mw, 4, 1.2f);
    drawMeter (g, { m.getX() + 54, m.getY() + 64, 14, 332 }, master[0]);
    // the limiter: a latching push button, in when on; its lamp glows while it's pulling the level down
    {
        const bool on = tape.limiterOn.load(), working = on && tape.limiterReduction.load() < -0.5f;
        drawButton (g, limiterArea(), "LIMIT", on, working ? recRed : ledOrange);
    }
    drawMeter (g, { m.getX() + 96, m.getY() + 64, 14, 332 }, master[1]);
    g.setColour (legend);
    g.setFont (label (10));
    for (auto [db, txt] : { std::pair<float, const char*> { 0.0f, "0" }, { -6.0f, "-6" }, { -12.0f, "-12" }, { -24.0f, "-24" }, { -48.0f, "-48" } })
    {
        const float y = m.getY() + 64 + 332 * (1.0f - juce::jmap (db, -48.0f, 3.0f, 0.0f, 1.0f));
        g.drawText (txt, (int) m.getX() + 4, (int) y - 6, 32, 12, juce::Justification::right);
    }
    g.setFont (label (12, true));
    g.drawText ("TRACKS", (int) m.getX() + 138, (int) m.getY() + 50, 120, 14, juce::Justification::left);
    g.setFont (label (11));
    const double rate = tape.getRate();
    const char* modeNames[] = { "ST", "MONO", "L", "R" };
    for (int t = 0; t < FourTrack::numTracks; ++t)
    {
        const double secs = (double) tape.getLength (t) / rate;
        g.setColour (tape.getLength (t) > 0 ? legend : legend.withAlpha (0.8f));
        g.drawText (juce::String (t + 1) + "  " + (tape.getLength (t) > 0 ? juce::String ((int) secs / 60).paddedLeft ('0', 2) + ":" + juce::String ((int) secs % 60).paddedLeft ('0', 2) : juce::String ("--:--"))
                        + "  " + modeNames[juce::jlimit (0, 3, tape.getMode (t))],
                    (int) m.getX() + 138, (int) m.getY() + 70 + t * 18, 130, 14, juce::Justification::left);
    }
    // the transport's character
    g.setColour (legend.withAlpha (0.85f));
    g.fillRect (juce::Rectangle<float> (m.getX() + 136.0f, m.getY() + 158.0f, 124.0f, 1.0f));
    g.setColour (legend);
    g.setFont (label (12, true));
    g.drawText ("TAPE", (int) m.getX() + 138, (int) m.getY() + 164, 120, 14, juce::Justification::left);
    const char* tn[] = { "WOW", "FLUTTER", "PITCH", "SAT", "HISS", "SPEED" };
    int ti = 0;
    for (auto* sl : { &wowKnob, &flutterKnob, &pitchKnob, &satKnob, &hissKnob, &speedKnob })
    {
        g.setFont (label (10, true));
        g.drawText (tn[ti], sl->getX() - 10, sl->getY() - 12, 60, 12, juce::Justification::centred);
        g.setFont (label (8.5f, true));
        const bool bip = sl == &pitchKnob || sl == &speedKnob;
        g.drawText (bip ? "-" : "0", sl->getX() - 7, sl->getBottom() - 5, 12, 10, juce::Justification::centred);
        g.drawText (bip ? "+" : "10", sl->getRight() - 5, sl->getBottom() - 5, 14, 10, juce::Justification::centred);
        ++ti;
    }
    if (std::abs (tape.pitch.load()) > 0.01f)
    {
        g.setFont (label (9, true));
        g.drawText (juce::String (tape.pitch.load(), 1) + " ST", pitchKnob.getX() - 10, pitchKnob.getBottom() + 4, 60, 10, juce::Justification::centred);
    }
    if (std::abs (tape.speed.load()) > 0.01f)
    {
        g.setFont (label (9, true));
        g.drawText ("x" + juce::String (FourTrack::speedRatio (tape.speed.load()), 2), speedKnob.getX() - 10, speedKnob.getBottom() + 4, 60, 10, juce::Justification::centred);
    }
    g.setColour (darkText);
    g.setFont (label (10, true));
    g.drawFittedText (tape.isFull() ? juce::String ("TAPE FULL") : status, (int) m.getX() + 138, (int) m.getY() + 386, 124, 26, juce::Justification::topLeft, 2);
    g.setFont (label (9));
    g.drawFittedText ("RIGHT-CLICK A CHANNEL TO BOUNCE OTHER TRACKS ONTO IT, OR TO ERASE IT", (int) m.getX() + 138, (int) m.getBottom() - 32, 124, 28, juce::Justification::bottomLeft, 3);
}

void TapePanel::drawDeck (juce::Graphics& g)
{
    auto d = deckArea().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.12f));
    g.fillRect (d.getX(), d.getBottom() + 2, d.getWidth(), 2.0f);
    g.setColour (legend.withAlpha (0.6f));
    g.fillRect (d.getX(), d.getBottom() + 4, d.getWidth(), 1.0f);
    g.setColour (legend);
    g.setFont (label (11, true));
    g.drawText ("4 TRACK  CASSETTE  RECORDER", (int) d.getX() + 22, (int) d.getY() - 4, 300, 14, juce::Justification::left);

    // the cassette well: a dark recess, the cassette in it (tape packs and hubs under the shell's
    // see-through window), and the smoked glass door over it
    auto w = cassette().toFloat();
    g.setColour (juce::Colour (0xff0b0a09));
    g.fillRoundedRectangle (w, 10);
    {
        juce::ColourGradient in (juce::Colours::black.withAlpha (0.8f), 0, w.getY(), juce::Colours::transparentBlack, 0, w.getY() + 18, false);
        g.setGradientFill (in);
        g.fillRoundedRectangle (w, 10);
    }
    auto cas = casRect();
    const float mm = cas.getWidth() / 100.4f;
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (cas.translated (0, 4).expanded (1), 3.2f * mm);
    const double rate = tape.getRate();
    const double side = rate * 60.0 * 10.0;     // the reels look full at ten minutes
    const float f = (float) juce::jlimit (0.0, 1.0, (double) tape.getPosition() / side);
    // tape packs keep their area: the supply side shrinks as the take-up side grows
    auto pack = [] (float frac) { constexpr float rh = 10.8f, rmax = 20.6f; return std::sqrt (rh * rh + (rmax * rmax - rh * rh) * frac); };
    const juce::Point<float> l { cas.getX() + (50.2f - 21.25f) * mm, cas.getY() + 26.0f * mm }, r { cas.getX() + (50.2f + 21.25f) * mm, cas.getY() + 26.0f * mm };
    drawReel (g, l, mm, pack (1.0f - f), reelAngle);
    drawReel (g, r, mm, pack (f), reelAngle * (pack (1.0f - f) / pack (f)) + 0.4f);
    if (cassetteImage.isValid())
    {
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.drawImage (cassetteImage, cas);
        if (tape.getSide() == 1)
        {
            // turned over: the label reads B
            const juce::Rectangle<float> box (cas.getX() + 8.7f * mm, cas.getY() + 6.4f * mm, 4.9f * mm, 6.3f * mm);
            g.setColour (juce::Colour (0xffc2c1b8));
            g.fillRect (box);
            g.setColour (juce::Colour (0xff444344));
            g.setFont (juce::FontOptions (box.getHeight() * 1.05f, juce::Font::bold));
            g.drawText ("B", box, juce::Justification::centred);
        }
    }
    if (! titleEditor.isVisible() && marker != nullptr)
    {
        // the title in ballpoint, a little askew, shrunk to fit the lines
        auto ta = titleArea();
        juce::Font pen (juce::FontOptions (marker).withHeight (7.4f * mm));
        while (pen.getHeight() > 3.4f * mm && juce::GlyphArrangement::getStringWidth (pen, title) > ta.getWidth())
            pen = pen.withHeight (pen.getHeight() - 0.5f);
        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (-0.02f, ta.getX(), ta.getBottom()));
        g.setColour (juce::Colour (0xf0182a7a));
        g.setFont (pen);
        g.drawText (title.isEmpty() ? juce::String ("click to write a title") : title, ta, juce::Justification::bottomLeft, true);
        g.restoreState();
    }
    {
        // the door: smoked glass with a soft reflection across it
        g.setColour (juce::Colour (0x22a0b0c0));
        g.fillRoundedRectangle (w, 10);
        juce::Path streak;
        streak.startNewSubPath (w.getX() + w.getWidth() * 0.18f, w.getY());
        streak.lineTo (w.getX() + w.getWidth() * 0.40f, w.getY());
        streak.lineTo (w.getX() + w.getWidth() * 0.16f, w.getBottom());
        streak.lineTo (w.getX() - w.getWidth() * 0.06f, w.getBottom());
        streak.closeSubPath();
        g.saveState();
        g.reduceClipRegion (juce::Path ([&] { juce::Path pp; pp.addRoundedRectangle (w, 10); return pp; }()));
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.07f), w.getX(), w.getY(), juce::Colours::white.withAlpha (0.0f), w.getX(), w.getBottom(), false));
        g.fillPath (streak);
        g.restoreState();
        g.setColour (juce::Colours::white.withAlpha (0.10f));
        g.drawRoundedRectangle (w.reduced (1), 9, 1.2f);
        g.setColour (juce::Colours::black);
        g.drawRoundedRectangle (w.expanded (1.5f), 11, 2.0f);
    }

    // counter window, with the REC / PLAY / CLICK lamps
    auto c = counterArea().toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.fillRoundedRectangle (c.translated (0, 2).expanded (2), 6);
    g.setColour (slot);
    g.fillRoundedRectangle (c, 5);
    const double secs = tape.getSeconds();
    juce::String text;
    if (const int ci = tape.countInBeat(); ci > 0) text = "COUNT " + juce::String (ci);
    else text = juce::String ((int) secs / 60).paddedLeft ('0', 2) + ":" + juce::String (std::fmod (secs, 60.0), 1).paddedLeft ('0', 4);
    g.setColour (tape.isRecording() ? recRed : ledOrange);
    g.setFont (Theme::mono (42, true));
    g.drawText (text, c.reduced (22, 0).withTrimmedBottom (14), juce::Justification::centredLeft);
    auto lamp = [&] (float x, const char* name, bool on, juce::Colour col)
    {
        g.setColour (on ? col : col.withAlpha (0.18f));
        g.fillEllipse (x, c.getBottom() - 20, 9, 9);
        g.setColour (legend.withAlpha (0.7f));
        g.setFont (label (9, true));
        g.drawText (name, (int) x + 13, (int) c.getBottom() - 22, 60, 13, juce::Justification::left);
    };
    lamp (c.getX() + 22, "REC", tape.isRecording(), recRed);
    lamp (c.getX() + 92, "PLAY", tape.isPlaying(), ledGreen);
    lamp (c.getX() + 166, "CLICK", tape.clickOn.load(), ledYellow);
    {
        // the master's waveform: the whole tape (at least 30 s), as the mix sounds now, with the head
        auto w = waveArea().toFloat();
        const double rate = tape.getRate();
        const auto span = juce::jmax (tape.getLongest(), (juce::int64) (30.0 * rate));
        const int cols = (int) w.getWidth() / 2;
        tape.masterOverview (0, span, cols, wave);
        const float mid = w.getCentreY(), half = w.getHeight() * 0.5f - 2;
        g.setColour (ledOrange.withAlpha (0.12f));
        g.drawHorizontalLine ((int) mid, w.getX(), w.getRight());
        const float head = w.getX() + (float) juce::jlimit (0.0, 1.0, (double) tape.getPosition() / (double) span) * w.getWidth();
        for (int i = 0; i < cols; ++i)
        {
            const float x = w.getX() + i * 2.0f;
            const float h = juce::jmax (0.5f, std::sqrt (wave[(size_t) i]) * half);
            g.setColour ((tape.isRecording() ? recRed : ledOrange).withAlpha (x < head ? 0.95f : 0.5f));
            g.fillRect (x, mid - h, 1.4f, h * 2);
        }
        g.setColour (juce::Colours::white.withAlpha (0.85f));
        g.fillRect (head - 0.75f, w.getY() - 2, 1.5f, w.getHeight() + 4);
        g.setColour (legend.withAlpha (0.5f));
        g.setFont (label (8, true));
        g.drawText ("MASTER", (int) w.getX(), (int) w.getBottom() + 2, 60, 10, juce::Justification::left);
        if (std::abs (tape.speed.load()) > 0.01f)
            g.drawText ("SPEED x" + juce::String (FourTrack::speedRatio (tape.speed.load()), 2), (int) w.getRight() - 90, (int) w.getBottom() + 2, 90, 10, juce::Justification::right);
    }

    // the transport keys
    const char* names[] = { "REW", "STOP", "PLAY", "REC" };
    for (int i = 0; i < 4; ++i)
    {
        const bool down = keyHeld == i || (i == 2 && tape.isPlaying() && ! tape.isRecording()) || (i == 3 && tape.isRecording());
        drawKey (g, key (i), names[i], down, i == 3 ? recRed : i == 2 ? ledGreen : juce::Colours::transparentBlack);
    }
    drawKey (g, flipArea(), tape.getSide() == 0 ? "FLIP TO B" : "FLIP TO A", keyHeld == 4, juce::Colours::transparentBlack);

    // click, tempo, bounce and the tape menu
    const bool bsp = followBsp && externalBpm && externalBpm() > 0.0;
    drawButton (g, clickArea(), "CLICK", tape.clickOn.load(), ledYellow);
    drawButton (g, bpmArea(), juce::String (tape.clickBpm.load(), 1) + (bsp ? " BSP" : " BPM"), false, juce::Colours::transparentBlack);
    drawButton (g, bounceArea(), bouncing.load() ? "BOUNCING" : "BOUNCE WAV", bouncing.load(), ledOrange);
    drawButton (g, printArea(), "PRINT TO 4", false, juce::Colours::transparentBlack);
    drawButton (g, tapeMenuArea(), "TAPE", false, juce::Colours::transparentBlack);
    for (int i = 0; i < inputs(); ++i)
        drawButton (g, fxArea (i), inputs() == 1 ? juce::String ("FX  /  DAC") : inputs() == 2 ? "FX " + juce::String::charToString ((juce::juce_wchar) ('A' + i)) + "  /  DAC"
                                                                                               : "FX " + juce::String::charToString ((juce::juce_wchar) ('A' + i)),
                    false, juce::Colours::transparentBlack);
    g.setColour (legend);
    g.setFont (label (12, true));
    const auto tapeName = tapeFile == juce::File() ? juce::String ("NEW TAPE (NOT SAVED)") : tapeFile.getFileNameWithoutExtension().toUpperCase();
    g.drawFittedText ("TAPE: " + tapeName + (tape.isDirty() ? " *" : ""), 1166, 146, 262, 16, juce::Justification::left, 1);
    g.setColour (darkText);
    g.setFont (label (10));
    g.drawFittedText ("Click the label to write a title. Drag the tempo; right-click CLICK for count-in and volume.", 1166, 166, 262, 40, juce::Justification::topLeft, 3);
}

juce::Rectangle<float> TapePanel::casRect() const
{
    const float cw = 318.0f, ch = cw * 63.8f / 100.4f;
    return juce::Rectangle<float> (cw, ch).withCentre (cassette().toFloat().getCentre().translated (0, 2));
}

juce::Rectangle<float> TapePanel::titleArea() const
{
    auto cas = casRect();
    const float mm = cas.getWidth() / 100.4f;
    return { cas.getX() + 17.0f * mm, cas.getY() + 6.4f * mm, 74.0f * mm, 7.6f * mm };
}

void TapePanel::editTitle()
{
    auto ta = titleArea();
    titleEditor.setFont (juce::FontOptions (marker).withHeight (ta.getHeight() * 0.8f));
    titleEditor.setBounds (ta.expanded (4, 3).toNearestInt());
    titleEditor.setText (title, false);
    titleEditor.setVisible (true);
    titleEditor.grabKeyboardFocus();
    titleEditor.selectAll();
    repaint();
}

void TapePanel::commitTitle()
{
    if (! titleEditor.isVisible()) return;
    titleEditor.setVisible (false);
    title = titleEditor.getText().trim();
    if (onTitleChange) onTitleChange (title);
    repaint();
}

void TapePanel::drawReel (juce::Graphics& g, juce::Point<float> c, float mm, float packR, float angle)
{
    // the tape pack: dark oxide brown, faint winding rings, a soft sheen, a crisp edge
    const float R = packR * mm;
    auto disc = [&] (float rad) { return juce::Rectangle<float> (rad * 2, rad * 2).withCentre (c); };
    g.setColour (juce::Colour (0xff3a2417));
    g.fillEllipse (disc (R));
    juce::Random rings (7);
    for (float rr = 11.2f * mm; rr < R - 0.5f; rr += 0.9f + rings.nextFloat() * 1.6f)
    {
        g.setColour ((rings.nextBool() ? juce::Colour (0xff5a3a26) : juce::Colour (0xff22140c)).withAlpha (0.35f + rings.nextFloat() * 0.3f));
        g.drawEllipse (disc (rr), 0.6f);
    }
    juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.16f), c.x - R * 0.45f, c.y - R * 0.55f, juce::Colours::transparentWhite, c.x + R * 0.3f, c.y + R * 0.4f, true);
    g.setGradientFill (sheen);
    g.fillEllipse (disc (R));
    g.setColour (juce::Colour (0xff6b4a33).withAlpha (0.8f));
    g.drawEllipse (disc (R - 0.4f), 0.8f);

    // the hub: off-white plastic with a dark centre and six teeth, turning
    g.setColour (juce::Colour (0xffd8d3c8));
    g.fillEllipse (disc (10.8f * mm));
    g.setColour (juce::Colour (0xffb6b0a3));
    g.drawEllipse (disc (10.8f * mm - 0.5f), 1.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff4f1ea), c.x - 4 * mm, c.y - 4 * mm, juce::Colour (0xffbdb7ab), c.x + 5 * mm, c.y + 5 * mm, false));
    g.fillEllipse (disc (5.8f * mm));
    g.setColour (juce::Colour (0xff1a1816));
    g.fillEllipse (disc (3.9f * mm));
    juce::Path teeth;
    for (int i = 0; i < 6; ++i)
    {
        juce::Path t;
        t.addRoundedRectangle (-0.75f * mm, -3.95f * mm, 1.5f * mm, 1.5f * mm, 0.3f * mm);
        teeth.addPath (t, juce::AffineTransform::rotation ((float) i * juce::MathConstants<float>::twoPi / 6.0f));
    }
    g.setColour (juce::Colour (0xffe8e4da));
    g.fillPath (teeth, juce::AffineTransform::rotation (angle).translated (c));
    // three spoke windows in the hub, so the turning shows
    for (int i = 0; i < 3; ++i)
    {
        const float a = angle + (float) i * juce::MathConstants<float>::twoPi / 3.0f;
        const auto pc = c + juce::Point<float> (std::sin (a), -std::cos (a)) * (8.3f * mm);
        g.setColour (juce::Colour (0xff3a2417).withAlpha (0.85f));
        g.fillEllipse (juce::Rectangle<float> (2.6f * mm, 2.6f * mm).withCentre (pc));
    }
}

void TapePanel::drawKey (juce::Graphics& g, juce::Rectangle<int> ri, const juce::String& name, bool down, juce::Colour led)
{
    // dark piano-style transport keys
    auto r = ri.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (r.translated (0, 6), 5);
    auto face = r.translated (0, down ? 5.0f : 0.0f);
    g.setGradientFill (juce::ColourGradient (down ? juce::Colour (0xff2a2a2a) : juce::Colour (0xff4a4a48), 0, face.getY(),
                                             down ? juce::Colour (0xff141414) : juce::Colour (0xff1e1e1d), 0, face.getBottom(), false));
    g.fillRoundedRectangle (face, 5);
    g.setColour (juce::Colours::white.withAlpha (down ? 0.05f : 0.16f));
    g.drawLine (face.getX() + 6, face.getY() + 1.5f, face.getRight() - 6, face.getY() + 1.5f, 1.0f);
    if (! led.isTransparent())
    {
        g.setColour (down ? led : led.withAlpha (0.22f));
        g.fillEllipse (face.getCentreX() - 4.5f, face.getY() + 12, 9, 9);
    }
    g.setColour (name == "REC" ? recRed : legend);
    g.setFont (label (14, true));
    g.drawText (name, face.withTrimmedTop (28), juce::Justification::centred);
}

void TapePanel::drawButton (juce::Graphics& g, juce::Rectangle<int> ri, const juce::String& name, bool on, juce::Colour led)
{
    // a small light-grey push button, with its LED when it has one
    auto r = ri.toFloat();
    const bool latched = on && ! led.isTransparent();
    g.setColour (juce::Colours::black.withAlpha (latched ? 0.55f : 0.35f));
    g.fillRoundedRectangle (latched ? r.expanded (1) : r.translated (0, 2), 3);
    if (latched) r = r.translated (0, 1.5f).reduced (0.5f);    // pushed in, sitting lower in its hole
    g.setGradientFill (latched ? juce::ColourGradient (juce::Colour (0xffaaa69e), 0, r.getY(), juce::Colour (0xffc4c0b8), 0, r.getBottom(), false)
                               : juce::ColourGradient (juce::Colour (0xffd9d5cd), 0, r.getY(), juce::Colour (0xffb5b1a9), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 3);
    auto t = r;
    if (! led.isTransparent())
    {
        g.setColour (on ? led : juce::Colour (0xff6b6762));
        g.fillEllipse (r.getX() + 7, r.getCentreY() - 3.5f, 7, 7);
        if (on) { g.setColour (led.withAlpha (0.35f)); g.fillEllipse (r.getX() + 4, r.getCentreY() - 6.5f, 13, 13); }
        t = t.withTrimmedLeft (12);
    }
    g.setColour (darkText);
    g.setFont (label (r.getWidth() < 60 ? 9.5f : 11.0f, true));
    g.drawText (name, t, juce::Justification::centred);
}

void TapePanel::drawSwitch (juce::Graphics& g, juce::Rectangle<int> si, const char* const* names, int count, int pos)
{
    // a black slot with a grey slide in it, the positions named above
    auto s = si.toFloat();
    const float step = s.getWidth() / (float) count;
    g.setColour (legend);
    g.setFont (label (10, true));
    for (int i = 0; i < count; ++i)
    {
        const float cx = s.getX() + step * 0.5f + (float) i * step;
        g.drawText (names[i], (int) (cx - step * 0.5f), (int) s.getY() - 15, (int) step, 12, juce::Justification::centred);
        g.fillRect (cx - 0.5f, s.getY() - 3, 1.0f, 2.0f);
    }
    g.setColour (juce::Colours::black.withAlpha (0.3f));
    g.fillRoundedRectangle (s.translated (0, 1).expanded (1), 3);
    g.setColour (slot);
    g.fillRoundedRectangle (s, 3);
    auto knob = juce::Rectangle<float> (count > 3 ? 20.0f : 24.0f, s.getHeight() + 2).withCentre ({ s.getX() + step * 0.5f + (float) pos * step, s.getCentreY() });
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xffcfcbc3), 0, knob.getY(), juce::Colour (0xff8d8982), 0, knob.getBottom(), false));
    g.fillRoundedRectangle (knob, 2);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    for (int i = -1; i <= 1; ++i) g.fillRect (knob.getCentreX() + (float) i * 4 - 0.5f, knob.getY() + 4, 1.0f, knob.getHeight() - 8);
}

void TapePanel::drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float level)
{
    // LED segments from -48 dB to +3 dB: green, yellow from -12, red from -3
    g.setColour (slot);
    g.fillRoundedRectangle (r.expanded (3), 2);
    const float db = juce::Decibels::gainToDecibels (level, -60.0f);
    constexpr int n = 24;
    const float segH = r.getHeight() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float segDb = juce::jmap ((float) (i + 1) / (float) n, -48.0f, 3.0f);
        const auto col = segDb > -3.0f ? recRed : segDb > -12.0f ? ledYellow : ledGreen;
        const bool lit = db >= segDb - 51.0f / (float) n;
        g.setColour (lit ? col : col.withAlpha (0.13f));
        g.fillRect (r.getX(), r.getBottom() - (float) (i + 1) * segH + 1.0f, r.getWidth(), segH - 2.0f);
    }
}

void TapePanel::drawStrip (juce::Graphics& g, int t)
{
    auto s = strip (t).toFloat();
    // the groove to the next channel
    g.setColour (groove);
    g.fillRect (s.getRight() + 3, s.getY(), 2.0f, s.getHeight());
    g.setColour (legend.withAlpha (0.5f));
    g.fillRect (s.getRight() + 5, s.getY(), 1.0f, s.getHeight());
    auto rule = [&] (float y) { g.setColour (legend.withAlpha (0.85f)); g.fillRect (s.getX() + 6, y, s.getWidth() - 12, 1.0f); };

    // TRIM and the channel number
    g.setColour (legend);
    g.setFont (label (12, true));
    g.drawText ("TRIM", (int) s.getX() + 12, (int) s.getY() + 6, 60, 14, juce::Justification::left);
    g.setFont (label (10, true));
    g.drawText ("-", (int) s.getX() + 10, (int) s.getY() + 70, 14, 12, juce::Justification::centred);
    g.drawText ("+", (int) s.getX() + 54, (int) s.getY() + 70, 14, 12, juce::Justification::centred);
    g.setFont (label (30, true));
    g.drawText (juce::String (t + 1), (int) s.getRight() - 52, (int) s.getY() + 4, 40, 34, juce::Justification::centredRight);
    rule (s.getY() + 80);

    // INPUT and MODE switches
    const bool three = inputs() == 3;
    const char* src2[] = { "A", "B", "A+B" };
    const char* src3[] = { "A", "B", "C", "ALL" };
    const char* modes[] = { "ST", "MONO", "L/R" };
    const char* srcIn[] = { "IN 1", "IN 2" };
    const char* modesIn[] = { "MONO", "STEREO" };
    const bool isIn = t == FourTrack::inputTrack;
    const auto positions = srcPositionsFor (t);
    int srcPos = 0;
    for (int i = 0; i < (int) positions.size(); ++i) if (positions[(size_t) i] == tape.getSource (t)) srcPos = i;
    g.setColour (legend);
    g.setFont (label (12, true));
    g.drawText (isIn ? "INPUT" : "INPUT", (int) s.getX() + 12, (int) s.getY() + 102, 60, 14, juce::Justification::left);
    const int m = tape.getMode (t);
    if (isIn && m == FourTrack::stereo)
    {
        // stereo takes both: IN 1 on the left, IN 2 on the right
        auto sl = srcSlot (t);
        g.setColour (legend.withAlpha (0.85f));
        g.setFont (label (10, true));
        g.drawText ("IN 1 L  +  IN 2 R", sl.getX(), sl.getY(), sl.getWidth(), sl.getHeight(), juce::Justification::centred);
    }
    else drawSwitch (g, srcSlot (t), isIn ? srcIn : three ? src3 : src2, (int) positions.size(), srcPos);
    g.setColour (legend);
    g.setFont (label (12, true));
    g.drawText ("MODE", (int) s.getX() + 12, (int) s.getY() + 148, 60, 14, juce::Justification::left);
    if (isIn) drawSwitch (g, modeSlot (t), modesIn, 2, m == FourTrack::stereo ? 1 : 0);
    else drawSwitch (g, modeSlot (t), modes, 3, m <= 1 ? m : 2);
    if (isIn)
    {
        drawButton (g, monitorArea(), "MONITOR IN", tape.monitorInput.load(), ledGreen);
    }
    if (m >= 2)
    {
        g.setColour (legend.withAlpha (0.8f));
        g.setFont (label (9, true));
        const int a = (t & ~1) + 1;
        g.drawText (juce::String (a) + "+" + juce::String (a + 1) + " PAIR: " + (m == 2 ? "LEFT" : "RIGHT"), (int) s.getX() + 76, (int) s.getY() + 166, 126, 10, juce::Justification::centred);
    }
    rule (s.getY() + 178);

    // EQ and PAN legends
    auto& k = strips[(size_t) t];
    const char* names[] = { "EQ HIGH", "EQ MID", "EQ LOW", "PAN" };
    int i = 0;
    for (auto* sl : { &k.hi, &k.mid, &k.low, &k.pan })
    {
        g.setColour (legend);
        g.setFont (label (11, true));
        g.drawText (names[i], sl->getX() - 18, sl->getY() - 11, 80, 12, juce::Justification::left);
        g.setFont (label (9, true));
        g.drawText (i == 3 ? "L" : "-", sl->getX() - 6, sl->getBottom() - 6, 12, 10, juce::Justification::centred);
        g.drawText (i == 3 ? "R" : "+", sl->getRight() - 6, sl->getBottom() - 6, 12, 10, juce::Justification::centred);
        ++i;
    }
    g.setColour (legend.withAlpha (0.85f));
    g.fillRect (s.getX() + 102, s.getY() + 182, 1.0f, s.getHeight() - 190);

    // REC / MUTE / SOLO
    const bool armed = tape.isArmed (t);
    const bool blink = tape.isRecording() || (juce::Time::getMillisecondCounter() / 400) % 2 == 0;
    drawButton (g, armArea (t), "REC", armed && blink, recRed);
    drawButton (g, muteArea (t), "MUTE", tape.isMuted (t), ledOrange);
    drawButton (g, soloArea (t), "SOLO", tape.isSoloed (t), ledYellow);

    // the fader's well: its scale, 10 to 0, and the meter beside it
    auto fw = faderWell (t).toFloat();
    g.setColour (well);
    g.fillRoundedRectangle (fw, 4);
    g.setColour (juce::Colours::black.withAlpha (0.4f));
    g.drawRoundedRectangle (fw, 4, 1.2f);
    auto vb = k.vol.getBounds().toFloat();
    const float top = vb.getY() + 23, bot = vb.getBottom() - 23;    // the cap's travel
    g.setFont (label (9, true));
    for (int n = 0; n <= 10; ++n)
    {
        const float y = bot - (bot - top) * (float) n / 10.0f * (1.0f / 1.25f) * 1.25f;
        const float yy = bot - (bot - top) * ((float) n / 10.0f);
        juce::ignoreUnused (y);
        g.setColour (legend);
        g.drawText (juce::String (n), (int) fw.getX() + 2, (int) yy - 5, 14, 10, juce::Justification::right);
        g.fillRect (fw.getX() + 18, yy, 8.0f, 1.0f);
    }
    drawMeter (g, meterArea (t).toFloat(), meter[t]);
}

//==============================================================================
void TapePanel::mouseDown (const juce::MouseEvent& e)
{
    // a knob or fader clicked: it's the one Up / Down turn now
    if (e.eventComponent != this)
    {
        if (auto* s = dynamic_cast<juce::Slider*> (e.eventComponent)) { selected = s; grabKeyboardFocus(); repaint(); }
        return;
    }
    grabKeyboardFocus();
    if (waveArea().expanded (0, 4).contains (e.getPosition()) && ! e.mods.isPopupMenu()) { scrubbing = true; scrubTo (e.x); return; }
    bpmAtDrag = tape.clickBpm.load();
    keyHeld = -1;
    for (int i = 0; i < 4; ++i)
        if (key (i).contains (e.getPosition()) && ! e.mods.isPopupMenu()) keyHeld = i;
    if (flipArea().contains (e.getPosition()) && ! e.mods.isPopupMenu()) keyHeld = 4;
    if (bpmArea().contains (e.getPosition())) setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    repaint();
}

void TapePanel::mouseDrag (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    if (scrubbing) { scrubTo (e.x); return; }
    // drag the tempo up and down, 1 BPM per 3 px (shift for tenths)
    if (! bpmArea().contains (e.getMouseDownPosition()) || e.mods.isPopupMenu()) return;
    const double step = e.mods.isShiftDown() ? 0.1 : 1.0 / 3.0;
    double v = bpmAtDrag - e.getDistanceFromDragStartY() * step;
    v = e.mods.isShiftDown() ? std::round (v * 10.0) / 10.0 : std::round (v);
    tape.clickBpm = juce::jlimit (30.0, 300.0, v);
    repaint();
}

void TapePanel::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    if (bpmArea().contains (e.getPosition())) tape.clickBpm = 120.0;
}

void TapePanel::mouseUp (const juce::MouseEvent& e)
{
    if (e.eventComponent != this) return;
    if (scrubbing) { scrubbing = false; return; }
    // right-click, or on a touch screen a long press without moving, opens the menus
    const bool popup = e.mods.isPopupMenu() || (e.source.isTouch() && e.getLengthOfMousePress() > 450 && ! e.mouseWasDraggedSinceMouseDown());
    auto p = e.getPosition();
    const int held = keyHeld;
    keyHeld = -1;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    if (bouncing.load()) return;
    if (clickArea().contains (p) && ! popup && e.mouseWasClicked()) tape.clickOn = ! tape.clickOn.load();
    else if ((clickArea().contains (p) || bpmArea().contains (p)) && popup)
    {
        juce::PopupMenu m;
        m.addItem (1, "Count in one bar before recording", true, tape.countIn.load());
        m.addItem (2, "Follow the BeatStep Pro's tempo", true, followBsp);
        juce::PopupMenu lv;
        for (int i = 1; i <= 4; ++i) lv.addItem (10 + i, juce::String (i * 25) + "%", true, std::abs (tape.clickLevel.load() - (float) i * 0.25f) < 0.01f);
        m.addSubMenu ("Click volume", lv);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
        {
            if (r == 1) tape.countIn = ! tape.countIn.load();
            else if (r == 2) followBsp = ! followBsp;
            else if (r > 10) tape.clickLevel = (float) (r - 10) * 0.25f;
        });
    }
    else if (bpmArea().contains (p)) {}
    else if (casRect().withHeight (casRect().getHeight() * 0.56f).contains (p.toFloat()) && ! popup) editTitle();
    else if (held == 0 && key (0).contains (p)) tape.rewind();
    else if (held == 1 && key (1).contains (p)) { if (! tape.isPlaying()) tape.rewind(); tape.stopWithWindDown(); }
    else if (held == 2 && key (2).contains (p)) tape.play();
    else if (held == 4 && flipArea().contains (p))
    {
        // a real deck stops to turn the cassette over (and the audio thread finishes its block first)
        const bool was = tape.isPlaying();
        tape.stop();
        juce::Component::SafePointer<TapePanel> self (this);
        juce::Timer::callAfterDelay (was ? 150 : 1, [self]
        {
            if (auto* q = self.getComponent(); q != nullptr && q->tape.flipSide())
            {
                q->status = q->tape.getSide() == 0 ? "SIDE A" : "SIDE B: SIDE A PLAYS BACKWARDS, TRACKS 4 3 2 1";
                q->repaint();
            }
        });
    }
    else if (held == 3 && key (3).contains (p))
    {
        bool any = false;
        for (int t = 0; t < FourTrack::numTracks; ++t) any = any || tape.isArmed (t);
        if (! any) { status = "ARM A TRACK FIRST: ITS REC BUTTON"; repaint(); return; }
        tape.record();
    }
    else if (tapeMenuArea().contains (p)) showTapeMenu();
    else if (limiterArea().contains (p)) { tape.limiterOn = ! tape.limiterOn.load(); if (onMasterChange) onMasterChange(); repaint(); }
    else if (onShowFx && fxArea (0).getUnion (fxArea (inputs() - 1)).contains (p))
    {
        for (int i = 0; i < inputs(); ++i)
            if (fxArea (i).contains (p)) onShowFx (i, fxArea (i));
    }
    else if (printArea().contains (p))
    {
        juce::PopupMenu m;
        const bool stopped = ! tape.isPlaying();
        m.addSectionHeader ("All tracks onto track 4, as you hear them");
        m.addItem (1, "Print: speed, pitch, tape, EQ, pan and levels in; tracks 1-3 and 5 freed", stopped && tape.getLongest() > 0);
        m.addItem (2, "Undo the last print", stopped && tape.canUndoPrint());
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
        {
            if (r == 1) print();
            else if (r == 2) undoPrint();
        });
    }
    else if (bounceArea().contains (p))
    {
        juce::PopupMenu m;
        m.addItem (1, "Bounce the mix to WAV");
        m.addItem (2, "Bounce the mix and each track (stems)");
        if (lastBounce.exists()) m.addItem (3, "Show the last bounce");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this] (int r)
        {
            if (r == 1 || r == 2) bounce (r == 2);
            else if (r == 3) lastBounce.revealToUser();
        });
    }
    else
        for (int t = 0; t < FourTrack::numTracks; ++t)
        {
            const auto positions = srcPositionsFor (t);
            const bool isIn = t == FourTrack::inputTrack;
            if (! (isIn && tape.getMode (t) == FourTrack::stereo))
                for (int s = 0; s < (int) positions.size(); ++s)
                    if (srcButton (t, s).contains (p) && ! popup) setSource (t, positions[(size_t) s]);
            for (int s = 0; s < modeCount (t); ++s)
                if (modeButton (t, s).contains (p) && ! popup)
                {
                    if (isIn) tape.setMode (t, s == 0 ? FourTrack::mono : FourTrack::stereo);
                    else setMode (t, s);
                }
            const int partner = ! isIn && tape.getMode (t) >= 2 ? (t ^ 1) : -1;     // a pair arms together
            if (isIn && (monitorArea().contains (p) || armArea (t).contains (p)) && onWantsInput) onWantsInput();
            if (isIn && monitorArea().contains (p)) tape.monitorInput = ! tape.monitorInput.load();
            else if (armArea (t).contains (p)) { const bool on = ! tape.isArmed (t); tape.setArmed (t, on); if (partner >= 0) tape.setArmed (partner, on); }
            else if (muteArea (t).contains (p)) tape.setMuted (t, ! tape.isMuted (t));
            else if (soloArea (t).contains (p)) tape.setSoloed (t, ! tape.isSoloed (t));
            else if (strip (t).contains (p) && popup && isIn)
            {
                juce::PopupMenu m;
                m.addSectionHeader ("TRACK 5 (AUDIO IN)");
                m.addItem (4, "Erase track 5 (kept in Misc. Project Recordings)", ! tape.isPlaying() && tape.getLength (t) > 0);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, t] (int r)
                {
                    if (r == 4) { archive (t, "erased"); tape.clearTrack (t); }
                    repaint();
                });
            }
            else if (strip (t).contains (p) && popup)
            {
                // bounce-down: other tracks mixed onto this one (as heard: EQ, pan, level, mutes)
                juce::PopupMenu m;
                const bool stopped = ! tape.isPlaying();
                int others = 0;
                for (int o = 0; o < FourTrack::numTracks; ++o)
                    if (o != t && tape.getLength (o) > 0) others |= 1 << o;
                auto names = [] (int mask) { juce::StringArray a; for (int o = 0; o < FourTrack::numTracks; ++o) if ((mask >> o) & 1) a.add (juce::String (o + 1)); return a.joinIntoString ("+"); };
                m.addSectionHeader ("TRACK " + juce::String (t + 1));
                if (others != 0)
                {
                    m.addItem (1, "Bounce tracks " + names (others) + " onto track " + juce::String (t + 1) + " and erase them", stopped);
                    m.addItem (2, "Bounce tracks " + names (others) + " onto track " + juce::String (t + 1) + ", keep them", stopped);
                    juce::PopupMenu pick;
                    for (int o = 0; o < FourTrack::numTracks; ++o)
                        for (int o2 = o + 1; o2 < FourTrack::numTracks; ++o2)
                            if (((others >> o) & 1) && ((others >> o2) & 1))
                                pick.addItem (100 + ((1 << o) | (1 << o2)), "Tracks " + juce::String (o + 1) + "+" + juce::String (o2 + 1) + " (and erase them)", stopped);
                    if (pick.getNumItems() > 0) m.addSubMenu ("Bounce two tracks onto track " + juce::String (t + 1), pick);
                }
                else
                    m.addItem (3, "Nothing on the other tracks to bounce", false);
                m.addSeparator();
                m.addItem (4, "Erase track " + juce::String (t + 1) + " (kept in Misc. Project Recordings)", stopped && tape.getLength (t) > 0);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, t, others] (int r)
                {
                    const int mask = r == 1 || r == 2 ? others : r >= 100 ? r - 100 : 0;
                    if (mask != 0)
                    {
                        archive (t, "before bounce");
                        if (r != 2)
                            for (int o = 0; o < FourTrack::numTracks; ++o)
                                if ((mask >> o) & 1) archive (o, "bounced");
                        juce::String err;
                        if (tape.bounceDown (t, mask, r != 2, err))
                        {
                            // the mix is in the track now: its strip back to flat, at unity
                            auto& k = strips[(size_t) t];
                            k.hi.setValue (0.0); k.mid.setValue (0.0); k.low.setValue (0.0); k.pan.setValue (0.0); k.vol.setValue (1.0);
                            status = "BOUNCED ONTO TRACK " + juce::String (t + 1);
                        }
                        else status = err;
                    }
                    else if (r == 4) { archive (t, "erased"); tape.clearTrack (t); }
                    repaint();
                });
            }
        }
    repaint();
}

void TapePanel::print()
{
    // the originals go to the takes library, as with any bounce
    for (int t = 0; t < FourTrack::numTracks; ++t) archive (t, "before print");
    const auto before = metaXml();
    juce::String err;
    if (! tape.printDown (err)) { status = err; repaint(); return; }
    metaBeforePrint = before;
    // what's printed in goes back to neutral so it doesn't act twice
    for (auto* s : { &speedKnob, &pitchKnob, &wowKnob, &flutterKnob, &hissKnob, &satKnob }) s->setValue (0.0, juce::sendNotificationSync);
    for (int t = 0; t < FourTrack::numTracks; ++t)
    {
        auto& k = strips[(size_t) t];
        k.hi.setValue (0.0); k.mid.setValue (0.0); k.low.setValue (0.0); k.pan.setValue (0.0);
        k.vol.setValue (t == 3 ? 1.0 : 0.8);
        tape.setMuted (t, false);
        tape.setSoloed (t, false);
    }
    status = "PRINTED ONTO TRACK 4: TRACKS 1-3 AND 5 ARE FREE (UNDO IN THE PRINT MENU)";
    repaint();
}

void TapePanel::undoPrint()
{
    if (! tape.undoPrint()) return;
    if (metaBeforePrint.isNotEmpty()) applyMeta (metaBeforePrint);
    metaBeforePrint = {};
    status = "PRINT UNDONE";
    repaint();
}

void TapePanel::bounce (bool stems)
{
    if (tape.getLongest() == 0) { status = "NOTHING RECORDED YET"; return; }
    tape.stop();
    auto folder = recordingsFolder ? recordingsFolder() : juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FM-1 Native");
    auto name = juce::File::createLegalFileName (title.trim());
    if (name.isEmpty()) name = "FM-1 4-track";
    auto file = folder.getChildFile (name + " " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S") + ".wav");
    bouncing.store (true);
    status = "BOUNCING TO " + folder.getFullPathName();
    juce::Thread::launch ([this, file, stems, safe = juce::Component::SafePointer<TapePanel> (this)]
    {
        juce::String err;
        const bool ok = tape.bounce (file, stems, err);
        juce::MessageManager::callAsync ([safe, ok, err, file]
        {
            if (auto* p = safe.getComponent())
            {
                p->bouncing.store (false);
                p->lastBounce = file;
                p->status = ok ? "SAVED " + file.getFileName() : err;
                p->repaint();
            }
        });
    });
}

//==============================================================================
juce::File TapePanel::tapesFolder() const
{
    auto root = recordingsFolder ? recordingsFolder() : juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FM-1 Native");
    return root.getChildFile ("Tapes");
}

juce::String TapePanel::metaXml() const
{
    juce::XmlElement x ("FM1TAPE");
    x.setAttribute ("version", 1);
    x.setAttribute ("title", title);
    x.setAttribute ("bpm", tape.clickBpm.load());
    x.setAttribute ("wow", tape.wow.load());
    x.setAttribute ("flutter", tape.flutter.load());
    x.setAttribute ("hiss", tape.hiss.load());
    x.setAttribute ("pitch", tape.pitch.load());
    x.setAttribute ("speed", tape.speed.load());
    x.setAttribute ("saturation", tape.saturation.load());
    x.setAttribute ("limiter", tape.limiterOn.load());
    x.setAttribute ("side", tape.getSide() == 0 ? "A" : "B");
    for (int t = 0; t < FourTrack::numTracks; ++t)
    {
        auto* e = x.createNewChildElement ("TRACK");
        e->setAttribute ("n", t + 1);
        e->setAttribute ("source", tape.getSource (t));
        e->setAttribute ("mode", tape.getMode (t));
        e->setAttribute ("trim", tape.getTrim (t));
        e->setAttribute ("level", tape.getLevel (t));
        e->setAttribute ("pan", tape.getPan (t));
        e->setAttribute ("hi", tape.getEq (t, FourTrack::high));
        e->setAttribute ("mid", tape.getEq (t, FourTrack::mid));
        e->setAttribute ("low", tape.getEq (t, FourTrack::low));
        e->setAttribute ("mute", tape.isMuted (t));
        e->setAttribute ("solo", tape.isSoloed (t));
    }
    return x.toString();
}

void TapePanel::applyMeta (const juce::String& text)
{
    auto x = juce::parseXML (text);
    if (x == nullptr || ! x->hasTagName ("FM1TAPE")) return;
    title = x->getStringAttribute ("title", title);
    if (onTitleChange) onTitleChange (title);
    if (x->hasAttribute ("bpm")) tape.clickBpm = juce::jlimit (30.0, 300.0, x->getDoubleAttribute ("bpm"));
    wowKnob.setValue (x->getDoubleAttribute ("wow", 0.2), juce::sendNotificationSync);
    flutterKnob.setValue (x->getDoubleAttribute ("flutter", 0.2), juce::sendNotificationSync);
    hissKnob.setValue (x->getDoubleAttribute ("hiss", 0.1), juce::sendNotificationSync);
    pitchKnob.setValue (x->getDoubleAttribute ("pitch", 0.0), juce::sendNotificationSync);
    speedKnob.setValue (x->getDoubleAttribute ("speed", 0.0), juce::sendNotificationSync);
    satKnob.setValue (x->getDoubleAttribute ("saturation", 0.0), juce::sendNotificationSync);
    tape.limiterOn = x->getBoolAttribute ("limiter", false);
    tape.setSideMark (x->getStringAttribute ("side", "A") == "B" ? 1 : 0);
    for (auto* e : x->getChildWithTagNameIterator ("TRACK"))
    {
        const int t = e->getIntAttribute ("n") - 1;
        if (t < 0 || t >= FourTrack::numTracks) continue;
        auto& k = strips[(size_t) t];
        if (t == FourTrack::inputTrack)
        {
            tape.setSource (t, juce::jlimit (4, 5, e->getIntAttribute ("source", 4)));
            tape.setMode (t, e->getIntAttribute ("mode", 1) == FourTrack::stereo ? FourTrack::stereo : FourTrack::mono);
        }
        else
        {
            tape.setSource (t, juce::jlimit (0, 3, e->getIntAttribute ("source")));
            tape.setMode (t, juce::jlimit (0, 3, e->getIntAttribute ("mode")));
        }
        k.trim.setValue (e->getDoubleAttribute ("trim", 0.0), juce::sendNotificationSync);
        k.vol.setValue (e->getDoubleAttribute ("level", 0.8), juce::sendNotificationSync);
        k.pan.setValue (e->getDoubleAttribute ("pan", 0.0), juce::sendNotificationSync);
        k.hi.setValue (e->getDoubleAttribute ("hi", 0.0), juce::sendNotificationSync);
        k.mid.setValue (e->getDoubleAttribute ("mid", 0.0), juce::sendNotificationSync);
        k.low.setValue (e->getDoubleAttribute ("low", 0.0), juce::sendNotificationSync);
        tape.setMuted (t, e->getBoolAttribute ("mute"));
        tape.setSoloed (t, e->getBoolAttribute ("solo"));
        tape.setArmed (t, false);
    }
}

bool TapePanel::openTape (const juce::File& f)
{
    tape.stop();
    juce::String meta, err;
    if (! tape.loadTape (f, meta, err)) { status = err; repaint(); return false; }
    applyMeta (meta);
    tapeFile = f;
    status = "OPENED " + f.getFileNameWithoutExtension();
    if (onTapeChange) onTapeChange (tapeFile);
    repaint();
    return true;
}

void TapePanel::saveTape (juce::File target)
{
    tape.stop();
    if (target == juce::File())
    {
        // a new tape goes in its own folder, named after its title
        auto name = juce::File::createLegalFileName (title.trim());
        if (name.isEmpty()) name = "Untitled tape";
        auto dir = tapesFolder().getChildFile (name);
        for (int i = 2; dir.exists(); ++i) dir = tapesFolder().getChildFile (name + " " + juce::String (i));
        target = dir.getChildFile (dir.getFileName() + ".fm1tape");
    }
    juce::String err;
    if (tape.saveTape (target, metaXml(), err))
    {
        tapeFile = target;
        status = "SAVED TO " + target.getParentDirectory().getFullPathName();
        if (onTapeChange) onTapeChange (tapeFile);
    }
    else
        status = err;
    repaint();
}

void TapePanel::whenSafe (std::function<void()> then)
{
    if (! needsSaving()) { then(); return; }
    juce::Component::SafePointer<TapePanel> self (this);
    const bool fresh = tapeFile == juce::File();
    auto* w = new juce::AlertWindow ("Save the tape?",
                                     "This tape has recording that hasn't been saved since the last take." + juce::String (fresh ? "\nName it to save it in the Tapes folder." : ""),
                                     juce::MessageBoxIconType::WarningIcon, this);
    if (fresh) w->addTextEditor ("name", title, "Tape name");
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Don't Save", 2);
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    w->enterModalState (true, juce::ModalCallbackFunction::create ([self, then, w, fresh] (int r)
    {
        auto* p = self.getComponent();
        if (p == nullptr || r == 0) return;
        if (r == 1)
        {
            if (fresh)
                if (auto nm = w->getTextEditorContents ("name").trim(); nm.isNotEmpty()) { p->title = nm; if (p->onTitleChange) p->onTitleChange (nm); }
            p->saveTape (p->tapeFile);
            if (p->tape.isDirty()) return;    // it didn't save: stay
        }
        else p->discarded = true;
        then();
    }), true);
}

void TapePanel::showTapeMenu()
{
    juce::PopupMenu m, open;
    juce::Array<juce::File> tapes;
    for (const auto& entry : juce::RangedDirectoryIterator (tapesFolder(), true, "*.fm1tape", juce::File::findFiles))
        tapes.add (entry.getFile());
    std::sort (tapes.begin(), tapes.end(), [] (const juce::File& a, const juce::File& b) { return a.getLastModificationTime() > b.getLastModificationTime(); });
    for (int i = 0; i < tapes.size() && i < 60; ++i)
        open.addItem (100 + i, tapes[i].getFileNameWithoutExtension(), true, tapes[i] == tapeFile);
    if (tapes.isEmpty()) open.addItem (99, "(no saved tapes yet)", false);
    m.addSectionHeader ("TAPES");
    m.addItem (1, "New tape");
    m.addSubMenu ("Open tape", open);
   #if ! JUCE_ANDROID
    m.addItem (2, "Open a tape from elsewhere...");
   #endif
    m.addSeparator();
    m.addItem (3, tapeFile == juce::File() ? juce::String ("Save tape") : "Save tape (" + tapeFile.getFileNameWithoutExtension() + ")");
    m.addItem (4, "Save as a new tape");
    m.addSeparator();
    m.addItem (5, "Show the tapes folder");
    juce::Component::SafePointer<TapePanel> self (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [self, tapes] (int r)
    {
        if (self == nullptr || r == 0) return;
        auto* p = self.getComponent();
        if (r == 1) p->whenSafe ([self] { if (auto* q = self.getComponent()) { q->tape.stop(); q->tape.newTape(); q->tapeFile = juce::File(); q->status = "NEW TAPE"; if (q->onTapeChange) q->onTapeChange ({}); q->editTitle(); } });
        else if (r >= 100) { auto f = tapes[r - 100]; p->whenSafe ([self, f] { if (auto* q = self.getComponent()) q->openTape (f); }); }
        else if (r == 2)
            p->whenSafe ([self]
            {
                auto* q = self.getComponent();
                if (q == nullptr) return;
                q->chooser = std::make_unique<juce::FileChooser> ("Open a tape", q->tapesFolder(), "*.fm1tape");
                q->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [self] (const juce::FileChooser& fc)
                {
                    if (auto* q2 = self.getComponent(); q2 != nullptr && fc.getResult().existsAsFile()) q2->openTape (fc.getResult());
                });
            });
        else if (r == 3) p->saveTape (p->tapeFile);
        else if (r == 4) p->saveTape ({});
        else if (r == 5) { auto f = p->tapesFolder(); f.createDirectory(); f.startAsProcess(); }
    });
}

void TapePanel::archive (int t, const juce::String& what)
{
    if (tape.getLength (t) == 0) return;
    if (tapeFile == juce::File()) saveTape ({});      // a tape gets its folder with its first take
    if (tapeFile == juce::File()) return;
    auto takes = tapeFile.getParentDirectory().getChildFile (FourTrack::miscFolderName);
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S");
    int n = 1;
    for (const auto& e : juce::RangedDirectoryIterator (takes, false, "Track " + juce::String (t + 1) + " - *.wav"))
        juce::ignoreUnused (e), ++n;
    auto f = takes.getChildFile ("Track " + juce::String (t + 1) + " - " + juce::String (n).paddedLeft ('0', 3) + " " + what + " " + stamp + ".wav");
    juce::String err;
    if (! tape.exportTrack (t, f, err)) status = err;
}

void TapePanel::setSource (int t, int src)
{
    tape.setSource (t, src);
    if (tape.getMode (t) >= 2) tape.setSource (t ^ 1, src);   // a pair records one synth
}

void TapePanel::setMode (int t, int which)
{
    const int partner = t ^ 1;
    const bool wasPair = tape.getMode (t) >= 2;
    if (which == 2)
    {
        // 1+2 or 3+4: the odd track takes the left side, the even the right, panned apart, one input
        const int left = t & ~1, right = left + 1;
        tape.setMode (left, FourTrack::leftOnly);
        tape.setMode (right, FourTrack::rightOnly);
        tape.setSource (right, tape.getSource (t));
        tape.setSource (left, tape.getSource (t));
        strips[(size_t) left].pan.setValue (-1.0);
        strips[(size_t) right].pan.setValue (1.0);
        tape.setArmed (partner, tape.isArmed (t));
    }
    else
    {
        tape.setMode (t, which);
        if (wasPair)
        {
            tape.setMode (partner, which);
            strips[(size_t) t].pan.setValue (0.0);
            strips[(size_t) partner].pan.setValue (0.0);
        }
    }
}
