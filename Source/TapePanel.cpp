#include "TapePanel.h"
#include "Theme.h"

namespace
{
    const juce::Colour panel { 0xff232220 }, panel2 { 0xff2e2c29 }, cream { 0xffe9e3d3 }, dim { 0xff8f8a7f };
    const juce::Colour recRed { 0xffe23b2e }, ledGreen { 0xff52c46a }, ledYellow { 0xffe6c229 }, slot { 0xff0f0e0d };

    juce::Font label (float size, bool bold = false) { return Theme::mono (size, bold); }

    // cream caps with a dark pointer and an orange arc, for the dark panel
    struct DeckKnob : public juce::LookAndFeel_V4
    {
        void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
        {
            auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
            const float d = juce::jmin (r.getWidth(), r.getHeight());
            auto c = r.withSizeKeepingCentre (d, d);
            juce::Path track;
            track.addCentredArc (c.getCentreX(), c.getCentreY(), d / 2, d / 2, 0, a0, a1, true);
            g.setColour (juce::Colour (0xff4a4744));
            g.strokePath (track, juce::PathStrokeType (3.0f));
            const bool bipolar = s.getMinimum() < 0.0;
            const float from = bipolar ? (a0 + a1) * 0.5f : a0, to = a0 + pos * (a1 - a0);
            juce::Path val;
            val.addCentredArc (c.getCentreX(), c.getCentreY(), d / 2, d / 2, 0, juce::jmin (from, to), juce::jmax (from, to), true);
            g.setColour (Theme::orange);
            g.strokePath (val, juce::PathStrokeType (3.0f));
            auto cap = c.reduced (d * 0.16f);
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillEllipse (cap.translated (0, 2));
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2eee4), cap.getX(), cap.getY(), juce::Colour (0xffb9b4a8), cap.getRight(), cap.getBottom(), false));
            g.fillEllipse (cap);
            const auto cx = c.getCentreX(), cy = c.getCentreY(), rr = d * 0.3f;
            g.setColour (panel);
            g.drawLine (cx + rr * 0.3f * std::sin (to), cy - rr * 0.3f * std::cos (to), cx + rr * std::sin (to), cy - rr * std::cos (to), 2.2f);
        }
    };

    // a long-throw fader: a dark slot with a scale, a silver cap with a line across
    struct DeckFader : public juce::LookAndFeel_V4
    {
        void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s) override
        {
            const float cx = (float) x + (float) w * 0.5f, top = (float) y + 10, bot = (float) (y + h) - 10;
            g.setColour (dim.withAlpha (0.6f));
            for (int i = 0; i <= 10; ++i)
            {
                const float yy = top + (bot - top) * (float) i / 10.0f;
                const float len = (i % 5 == 0) ? 12.0f : 7.0f;
                g.drawLine (cx - 10 - len, yy, cx - 10, yy, 1.0f);
                g.drawLine (cx + 10, yy, cx + 10 + len, yy, 1.0f);
            }
            // unity (0.8 = the default) marked in orange
            const float unity = bot - (bot - top) * (float) ((0.8 - s.getMinimum()) / (s.getMaximum() - s.getMinimum()));
            g.setColour (Theme::orange);
            g.drawLine (cx + 10, unity, cx + 24, unity, 1.6f);
            g.setColour (slot);
            g.fillRoundedRectangle (cx - 3, top - 4, 6, bot - top + 8, 3);
            auto cap = juce::Rectangle<float> (40, 22).withCentre ({ cx, pos });
            g.setColour (juce::Colours::black.withAlpha (0.5f));
            g.fillRoundedRectangle (cap.translated (0, 3), 3);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffeeeeea), 0, cap.getY(), juce::Colour (0xff9d9d98), 0, cap.getBottom(), false));
            g.fillRoundedRectangle (cap, 3);
            g.setColour (panel);
            g.fillRect (cap.getX() + 3, cap.getCentreY() - 1, cap.getWidth() - 6, 2.0f);
        }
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
        setup (k.hi,  -12, 12, tape.getEq (i, FourTrack::high), 0, "HI (5 kHz)",   [this, i] (double v) { tape.setEq (i, FourTrack::high, (float) v); }, false);
        setup (k.mid, -12, 12, tape.getEq (i, FourTrack::mid),  0, "MID (1.2 kHz)", [this, i] (double v) { tape.setEq (i, FourTrack::mid, (float) v); }, false);
        setup (k.low, -12, 12, tape.getEq (i, FourTrack::low),  0, "LOW (200 Hz)",  [this, i] (double v) { tape.setEq (i, FourTrack::low, (float) v); }, false);
        setup (k.pan, -1, 1, tape.getPan (i), 0, "PAN", [this, i] (double v) { tape.setPan (i, (float) v); }, false);
        setup (k.vol, 0, 1.25, tape.getLevel (i), 0.8, "LEVEL", [this, i] (double v) { tape.setLevel (i, (float) v); }, true);
    }
    setSize (baseW, baseH);
    startTimerHz (30);
}

TapePanel::~TapePanel()
{
    for (auto& k : strips)
        for (auto* s : { &k.hi, &k.mid, &k.low, &k.pan, &k.vol })
            s->setLookAndFeel (nullptr);
}

void TapePanel::resized()
{
    for (int t = 0; t < FourTrack::numTracks; ++t)
    {
        auto s = strip (t);
        auto& k = strips[(size_t) t];
        int y = s.getY() + 108;
        for (auto* sl : { &k.hi, &k.mid, &k.low, &k.pan })
        {
            sl->setBounds (s.getX() + 26, y, 50, 50);
            y += 74;
        }
        k.vol.setBounds (s.getX() + 112, s.getY() + 90, 64, 312);
    }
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
    if (isShowing()) repaint();
}

//==============================================================================
void TapePanel::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff151413));
    drawDeck (g);
    for (int t = 0; t < FourTrack::numTracks; ++t) drawStrip (g, t);

    // master: the stereo output, and the deck's messages
    auto m = masterArea().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (m, 10);
    g.setColour (cream);
    g.setFont (label (13, true));
    g.drawText ("MASTER", m.getX() + 16, m.getY() + 12, 120, 20, juce::Justification::left);
    g.setColour (dim);
    g.setFont (label (10));
    g.drawText ("OUT  L      R", m.getX() + 16, m.getY() + 40, 140, 14, juce::Justification::left);
    drawMeter (g, { m.getX() + 52, m.getY() + 64, 20, 330 }, master[0]);
    drawMeter (g, { m.getX() + 92, m.getY() + 64, 20, 330 }, master[1]);
    g.setColour (dim);
    for (auto [db, txt] : { std::pair<float, const char*> { 0.0f, "0" }, { -6.0f, "-6" }, { -12.0f, "-12" }, { -24.0f, "-24" }, { -48.0f, "-48" } })
    {
        const float y = m.getY() + 64 + 330 * (1.0f - juce::jmap (db, -48.0f, 3.0f, 0.0f, 1.0f));
        g.drawText (txt, (int) m.getX() + 8, (int) y - 6, 38, 12, juce::Justification::right);
    }
    g.setColour (cream);
    g.setFont (label (11, true));
    g.drawText ("TRACKS", m.getX() + 136, m.getY() + 64, 120, 14, juce::Justification::left);
    g.setFont (label (10));
    const double rate = tape.getRate();
    for (int t = 0; t < FourTrack::numTracks; ++t)
    {
        const double secs = (double) tape.getLength (t) / rate;
        g.setColour (tape.getLength (t) > 0 ? cream : dim);
        g.drawText (juce::String (t + 1) + "  " + (tape.getLength (t) > 0 ? juce::String ((int) secs / 60).paddedLeft ('0', 2) + ":" + juce::String ((int) secs % 60).paddedLeft ('0', 2) : juce::String ("--:--")),
                    (int) m.getX() + 136, (int) m.getY() + 84 + t * 18, 120, 14, juce::Justification::left);
    }
    g.setColour (dim);
    g.setFont (label (9));
    g.drawFittedText (tape.isFull() ? juce::String ("TAPE FULL") : status, (int) m.getX() + 136, (int) m.getY() + 170, 120, 120, juce::Justification::topLeft, 10);
    g.drawFittedText ("RIGHT-CLICK A STRIP TO ERASE ITS TRACK", (int) m.getX() + 136, (int) m.getBottom() - 54, 120, 40, juce::Justification::bottomLeft, 3);
}

void TapePanel::drawDeck (juce::Graphics& g)
{
    auto d = deckArea().toFloat();
    g.setGradientFill (juce::ColourGradient (panel2, 0, d.getY(), panel, 0, d.getBottom(), false));
    g.fillRoundedRectangle (d, 12);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawRoundedRectangle (d.reduced (0.5f), 12, 1);
    g.setColour (dim);
    g.setFont (label (10, true));
    g.drawText ("4-TRACK CASSETTE RECORDER", (int) d.getX() + 24, (int) d.getY() + 6, 300, 16, juce::Justification::left);

    // the cassette window: smoked glass, a cassette inside with its label and two reels
    auto w = cassette().toFloat();
    g.setColour (slot);
    g.fillRoundedRectangle (w, 10);
    auto shell = w.reduced (14, 12);
    g.setColour (juce::Colour (0xff3a3835));
    g.fillRoundedRectangle (shell, 8);
    auto lab = shell.reduced (16, 10).withHeight (30);
    g.setColour (cream);
    g.fillRoundedRectangle (lab, 3);
    g.setColour (Theme::orange);
    g.fillRect (lab.getX(), lab.getBottom() - 8, lab.getWidth(), 4.0f);
    g.setColour (panel);
    g.setFont (label (12, true));
    g.drawText ("FM-1 NATIVE", lab.reduced (10, 4), juce::Justification::topLeft);
    g.setFont (label (10));
    g.drawText ("SIDE A   4 TRACKS", lab.reduced (10, 4), juce::Justification::topRight);

    const double rate = tape.getRate();
    const double side = rate * 60.0 * 10.0;     // the reels look full at ten minutes
    const float f = (float) juce::jlimit (0.0, 1.0, (double) tape.getPosition() / side);
    const juce::Point<float> l { shell.getX() + 128, shell.getY() + 104 }, r { shell.getRight() - 128, shell.getY() + 104 };
    const float lr = 24 + 34 * (1 - f), rr = 24 + 34 * f;
    // the tape between them, over the head at the bottom
    g.setColour (juce::Colour (0xff4a2c1c));
    const float headY = shell.getBottom() - 10;
    g.drawLine (l.x - lr * 0.2f, l.y + lr, shell.getCentreX() - 40, headY, 2.0f);
    g.drawLine (shell.getCentreX() - 40, headY, shell.getCentreX() + 40, headY, 2.0f);
    g.drawLine (shell.getCentreX() + 40, headY, r.x + rr * 0.2f, r.y + rr, 2.0f);
    drawReel (g, l, lr, reelAngle);
    drawReel (g, r, rr, reelAngle + 0.5f);
    // the window between the reels
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (juce::Rectangle<float> (120, 40).withCentre ({ shell.getCentreX(), l.y }), 6);
    g.setColour (juce::Colours::white.withAlpha (0.08f));
    g.drawRoundedRectangle (juce::Rectangle<float> (120, 40).withCentre ({ shell.getCentreX(), l.y }), 6, 1);

    // counter, with the REC and PLAY lamps
    auto c = juce::Rectangle<float> (610, 40, 400, 96);
    g.setColour (slot);
    g.fillRoundedRectangle (c, 8);
    const double secs = tape.getSeconds();
    juce::String text;
    if (const int ci = tape.countInBeat(); ci > 0) text = "COUNT " + juce::String (ci);
    else text = juce::String ((int) secs / 60).paddedLeft ('0', 2) + ":" + juce::String (std::fmod (secs, 60.0), 1).paddedLeft ('0', 4);
    g.setColour (tape.isRecording() ? recRed : Theme::orange);
    g.setFont (label (44, true));
    g.drawText (text, c.reduced (22, 0).withTrimmedBottom (14), juce::Justification::centredLeft);
    auto lamp = [&] (float x, const char* name, bool on, juce::Colour col)
    {
        g.setColour (on ? col : col.withAlpha (0.18f));
        g.fillEllipse (x, c.getBottom() - 22, 10, 10);
        g.setColour (dim);
        g.setFont (label (9, true));
        g.drawText (name, (int) x + 14, (int) c.getBottom() - 24, 60, 14, juce::Justification::left);
    };
    lamp (c.getX() + 22, "REC", tape.isRecording(), recRed);
    lamp (c.getX() + 92, "PLAY", tape.isPlaying(), ledGreen);
    lamp (c.getX() + 166, "CLICK", tape.clickOn.load(), ledYellow);

    // the transport keys
    const char* names[] = { "<< REWIND", "STOP", "PLAY", "REC" };
    for (int i = 0; i < 4; ++i)
    {
        const bool down = keyHeld == i || (i == 2 && tape.isPlaying() && ! tape.isRecording()) || (i == 3 && tape.isRecording());
        drawKey (g, key (i), names[i], down, i == 3 ? recRed : i == 2 ? ledGreen : juce::Colours::transparentBlack);
    }

    // click, tempo and bounce
    auto box = [&] (juce::Rectangle<int> r, const juce::String& t, bool on, juce::Colour fill)
    {
        g.setColour (on ? fill : panel2.brighter (0.15f));
        g.fillRoundedRectangle (r.toFloat(), 4);
        g.setColour (on ? panel : cream);
        g.setFont (label (11, true));
        g.drawText (t, r, juce::Justification::centred);
    };
    box (clickArea(), "CLICK", tape.clickOn.load(), ledYellow);
    const bool bsp = followBsp && externalBpm && externalBpm() > 0.0;
    box (bpmArea(), juce::String (tape.clickBpm.load(), 1) + (bsp ? " BSP" : " BPM"), false, cream);
    box (bounceArea(), bouncing.load() ? "BOUNCING..." : "BOUNCE TO WAV", ! bouncing.load(), Theme::orange);
    g.setColour (dim);
    g.setFont (label (9));
    g.drawFittedText ("DRAG THE TEMPO. RIGHT-CLICK CLICK FOR COUNT-IN AND VOLUME.", 1036, 122, 164, 28, juce::Justification::topLeft, 3);
}

void TapePanel::drawReel (juce::Graphics& g, juce::Point<float> c, float tapeR, float angle)
{
    g.setColour (juce::Colour (0xff3b2418));                   // the tape wound on it
    g.fillEllipse (juce::Rectangle<float> (tapeR * 2, tapeR * 2).withCentre (c));
    g.setColour (juce::Colour (0xff5a3a28).withAlpha (0.6f));
    g.drawEllipse (juce::Rectangle<float> (tapeR * 2 - 6, tapeR * 2 - 6).withCentre (c), 1.0f);
    g.setColour (cream);                                         // the hub with its teeth
    g.fillEllipse (juce::Rectangle<float> (40, 40).withCentre (c));
    g.setColour (slot);
    g.fillEllipse (juce::Rectangle<float> (22, 22).withCentre (c));
    juce::Path teeth;
    for (int i = 0; i < 6; ++i)
        teeth.addRectangle (-2.0f, -11.0f, 4.0f, 5.0f), teeth.applyTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::twoPi / 6));
    g.setColour (cream);
    g.fillPath (teeth, juce::AffineTransform::rotation (angle).translated (c));
}

void TapePanel::drawKey (juce::Graphics& g, juce::Rectangle<int> ri, const juce::String& name, bool down, juce::Colour led)
{
    auto r = ri.toFloat();
    g.setColour (juce::Colours::black.withAlpha (0.55f));
    g.fillRoundedRectangle (r.translated (0, 6), 6);
    auto face = r.translated (0, down ? 5.0f : 0.0f);
    g.setGradientFill (juce::ColourGradient (down ? juce::Colour (0xffc9c9c4) : juce::Colour (0xfff0f0ec), 0, face.getY(),
                                             down ? juce::Colour (0xff8f8f8a) : juce::Colour (0xffacaca7), 0, face.getBottom(), false));
    g.fillRoundedRectangle (face, 6);
    g.setColour (juce::Colours::white.withAlpha (down ? 0.1f : 0.5f));
    g.drawLine (face.getX() + 8, face.getY() + 1.5f, face.getRight() - 8, face.getY() + 1.5f, 1.0f);
    if (! led.isTransparent())
    {
        g.setColour (down ? led : led.withAlpha (0.25f));
        g.fillEllipse (face.getCentreX() - 5, face.getY() + 12, 10, 10);
    }
    g.setColour (name == "REC" ? recRed : panel);
    g.setFont (label (12, true));
    g.drawText (name, face.withTrimmedTop (30), juce::Justification::centred);
}

void TapePanel::drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float level)
{
    // LED segments from -48 dB to +3 dB: green, yellow from -12, red from -3
    g.setColour (slot);
    g.fillRoundedRectangle (r.expanded (3), 3);
    const float db = juce::Decibels::gainToDecibels (level, -60.0f);
    constexpr int n = 24;
    const float segH = r.getHeight() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const float segDb = juce::jmap ((float) (i + 1) / (float) n, -48.0f, 3.0f);
        const auto col = segDb > -3.0f ? recRed : segDb > -12.0f ? ledYellow : ledGreen;
        const bool lit = db >= segDb - 51.0f / (float) n;
        g.setColour (lit ? col : col.withAlpha (0.12f));
        g.fillRect (r.getX(), r.getBottom() - (float) (i + 1) * segH + 1.0f, r.getWidth(), segH - 2.0f);
    }
}

void TapePanel::drawStrip (juce::Graphics& g, int t)
{
    auto s = strip (t).toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (s, 10);
    g.setColour (juce::Colours::white.withAlpha (0.05f));
    g.drawRoundedRectangle (s.reduced (0.5f), 10, 1);

    g.setColour (Theme::orange);
    g.setFont (label (26, true));
    g.drawText (juce::String (t + 1), (int) s.getX() + 12, (int) s.getY() + 8, 36, 30, juce::Justification::centredLeft);
    const char* src[] = { "A", "B", "A+B" };
    for (int i = 0; i < 3; ++i)
    {
        auto b = srcButton (t, i).toFloat();
        const bool on = tape.getSource (t) == i;
        g.setColour (on ? cream : panel2.brighter (0.15f));
        g.fillRoundedRectangle (b, 4);
        g.setColour (on ? panel : dim);
        g.setFont (label (11, true));
        g.drawText (src[i], b, juce::Justification::centred);
    }
    g.setColour (dim);
    g.setFont (label (8));
    g.drawText ("INPUT", (int) s.getX() + 52, (int) s.getY() + 2, 140, 10, juce::Justification::left);

    auto button = [&] (juce::Rectangle<int> r, const char* name, bool on, juce::Colour col)
    {
        g.setColour (on ? col : panel2.brighter (0.15f));
        g.fillRoundedRectangle (r.toFloat(), 4);
        g.setColour (on ? (col == recRed ? cream : panel) : cream);
        g.setFont (label (11, true));
        g.drawText (name, r, juce::Justification::centred);
    };
    const bool armed = tape.isArmed (t);
    const bool blink = tape.isRecording() || (juce::Time::getMillisecondCounter() / 400) % 2 == 0;
    button (armArea (t), "REC", armed && blink, recRed);
    if (armed && ! blink) { g.setColour (recRed); g.drawRoundedRectangle (armArea (t).toFloat(), 4, 1.5f); }
    button (muteArea (t), "MUTE", tape.isMuted (t), cream);
    button (soloArea (t), "SOLO", tape.isSoloed (t), ledYellow);

    // knob labels, the fader's scale, the meter
    auto& k = strips[(size_t) t];
    g.setColour (dim);
    g.setFont (label (10, true));
    const char* names[] = { "HI", "MID", "LOW", "PAN" };
    int i = 0;
    for (auto* sl : { &k.hi, &k.mid, &k.low, &k.pan })
        g.drawText (names[i++], sl->getX() - 20, sl->getY() - 14, sl->getWidth() + 40, 12, juce::Justification::centred);
    g.drawText ("LEVEL", k.vol.getX(), (int) s.getBottom() - 20, k.vol.getWidth(), 12, juce::Justification::centred);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.fillRect (s.getX() + 100, s.getY() + 88, 1.0f, s.getHeight() - 100);
    drawMeter (g, meterArea (t).toFloat(), meter[t]);
}

//==============================================================================
void TapePanel::mouseDown (const juce::MouseEvent& e)
{
    bpmAtDrag = tape.clickBpm.load();
    keyHeld = -1;
    for (int i = 0; i < 4; ++i)
        if (key (i).contains (e.getPosition()) && ! e.mods.isPopupMenu()) keyHeld = i;
    if (bpmArea().contains (e.getPosition())) setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    repaint();
}

void TapePanel::mouseDrag (const juce::MouseEvent& e)
{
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
    if (bpmArea().contains (e.getPosition())) tape.clickBpm = 120.0;
}

void TapePanel::mouseUp (const juce::MouseEvent& e)
{
    auto p = e.getPosition();
    const int held = keyHeld;
    keyHeld = -1;
    setMouseCursor (juce::MouseCursor::NormalCursor);
    if (bouncing.load()) return;
    if (clickArea().contains (p) && ! e.mods.isPopupMenu() && e.mouseWasClicked()) tape.clickOn = ! tape.clickOn.load();
    else if ((clickArea().contains (p) || bpmArea().contains (p)) && e.mods.isPopupMenu())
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
    else if (held == 0 && key (0).contains (p)) tape.rewind();
    else if (held == 1 && key (1).contains (p)) { if (! tape.isPlaying()) tape.rewind(); tape.stop(); }
    else if (held == 2 && key (2).contains (p)) tape.play();
    else if (held == 3 && key (3).contains (p))
    {
        bool any = false;
        for (int t = 0; t < FourTrack::numTracks; ++t) any = any || tape.isArmed (t);
        if (! any) { status = "ARM A TRACK FIRST: ITS REC BUTTON"; repaint(); return; }
        tape.record();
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
            for (int s = 0; s < 3; ++s)
                if (srcButton (t, s).contains (p)) tape.setSource (t, s);
            if (armArea (t).contains (p)) tape.setArmed (t, ! tape.isArmed (t));
            else if (muteArea (t).contains (p)) tape.setMuted (t, ! tape.isMuted (t));
            else if (soloArea (t).contains (p)) tape.setSoloed (t, ! tape.isSoloed (t));
            else if (strip (t).contains (p) && e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addItem (1, "Erase track " + juce::String (t + 1), ! tape.isPlaying() && tape.getLength (t) > 0);
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [this, t] (int r)
                {
                    if (r == 1) tape.clearTrack (t);
                });
            }
        }
    repaint();
}

void TapePanel::bounce (bool stems)
{
    if (tape.getLongest() == 0) { status = "NOTHING RECORDED YET"; return; }
    tape.stop();
    auto folder = recordingsFolder ? recordingsFolder() : juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile ("FM-1 Native");
    auto file = folder.getChildFile ("FM-1 4-track " + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H%M%S") + ".wav");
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
