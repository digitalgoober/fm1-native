#include "TapePanel.h"
#include "KnobLook.h"
#include "Theme.h"

TapePanel::TapePanel (FourTrack& t) : tape (t)
{
    look = std::make_unique<KnobLook>();
    for (int i = 0; i < FourTrack::numTracks; ++i)
    {
        auto& k = knobs[(size_t) i];
        auto setup = [&] (juce::Slider& s, double lo, double hi, double v, const char* tip, std::function<void (double)> set)
        {
            s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
            s.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
            s.setRange (lo, hi, 0.0);
            s.setValue (v, juce::dontSendNotification);
            s.setDoubleClickReturnValue (true, v);
            s.setTooltip (tip);
            s.setLookAndFeel (look.get());
            s.onValueChange = [&s, set] { set (s.getValue()); };
            addAndMakeVisible (s);
        };
        setup (k.hi,  -12, 12, tape.getEq (i, FourTrack::high), "HI (5 kHz)",   [this, i] (double v) { tape.setEq (i, FourTrack::high, (float) v); });
        setup (k.mid, -12, 12, tape.getEq (i, FourTrack::mid),  "MID (1.2 kHz)", [this, i] (double v) { tape.setEq (i, FourTrack::mid, (float) v); });
        setup (k.low, -12, 12, tape.getEq (i, FourTrack::low),  "LOW (200 Hz)",  [this, i] (double v) { tape.setEq (i, FourTrack::low, (float) v); });
        setup (k.pan, -1, 1, tape.getPan (i), "PAN", [this, i] (double v) { tape.setPan (i, (float) v); });
        setup (k.vol, 0, 1.25, tape.getLevel (i), "VOLUME", [this, i] (double v) { tape.setLevel (i, (float) v); });
    }
    startTimerHz (30);
}

TapePanel::~TapePanel()
{
    for (auto& k : knobs)
        for (auto* s : { &k.hi, &k.mid, &k.low, &k.pan, &k.vol })
            s->setLookAndFeel (nullptr);
}

juce::Rectangle<int> TapePanel::strip (int t) const
{
    const int x0 = 250, w = (getWidth() - x0) / FourTrack::numTracks;
    return { x0 + t * w, 0, w, getHeight() };
}

void TapePanel::resized()
{
    for (int t = 0; t < FourTrack::numTracks; ++t)
    {
        auto s = strip (t);
        auto& k = knobs[(size_t) t];
        const int y = s.getY() + 52, sz = 44;
        const int gap = juce::jmax (4, (s.getWidth() - 20 - 5 * sz) / 4);
        int x = s.getX() + 10;
        for (auto* sl : { &k.hi, &k.mid, &k.low, &k.pan, &k.vol })
        {
            sl->setBounds (x, y, sz, sz);
            x += sz + gap;
        }
    }
}

void TapePanel::timerCallback()
{
    tape.maintain();
    if (followBsp && externalBpm)
        if (const double b = externalBpm(); b > 0.0) tape.clickBpm = std::round (b * 10.0) / 10.0;
    for (int t = 0; t < FourTrack::numTracks; ++t)
        meter[t] = juce::jmax (tape.takePeak (t), meter[t] * 0.85f);
    repaint();
}

void TapePanel::paint (juce::Graphics& g)
{
    g.fillAll (Theme::paper);
    g.setColour (Theme::ink);
    g.fillRect (0, 0, getWidth(), 2);

    // transport: the counter, return / stop / play / record, bounce
    g.setFont (Theme::mono (10.0f));
    g.setColour (Theme::grey);
    g.drawText ("4-TRACK", 16, 10, 120, 14, juce::Justification::centredLeft);
    {
        // the click and its tempo (drag it; follows the BeatStep Pro while its clock runs)
        auto c = clickArea();
        const bool on = tape.clickOn.load();
        if (on) { g.setColour (Theme::ink); g.fillRect (c); }
        g.setColour (Theme::ink);
        g.drawRect (c.toFloat(), 1.2f);
        g.setColour (on ? Theme::paper : Theme::ink);
        g.setFont (Theme::mono (10.0f, true));
        g.drawText ("CLICK", c, juce::Justification::centred);
        auto t = bpmArea();
        g.setColour (Theme::ink);
        g.drawRect (t.toFloat(), 1.2f);
        const bool bsp = followBsp && externalBpm && externalBpm() > 0.0;
        g.setFont (Theme::mono (10.0f));
        g.drawText (juce::String (tape.clickBpm.load(), 1) + (bsp ? " BSP" : " BPM"), t, juce::Justification::centred);
    }
    const double secs = tape.getSeconds();
    const int mins = (int) secs / 60;
    g.setColour (tape.isRecording() ? Theme::orange : Theme::ink);
    g.setFont (Theme::mono (30.0f, true));
    if (const int ci = tape.countInBeat(); ci > 0)
    {
        g.setColour (Theme::orange);
        g.drawText ("COUNT " + juce::String (ci), 16, 26, 220, 40, juce::Justification::centredLeft);
    }
    else
        g.drawText (juce::String (mins).paddedLeft ('0', 2) + ":" + juce::String (std::fmod (secs, 60.0), 1).paddedLeft ('0', 4),
                    16, 26, 220, 40, juce::Justification::centredLeft);
    const char* labels[] = { "|<<", "STOP", "PLAY", "REC" };
    for (int i = 0; i < 4; ++i)
    {
        auto r = button (i);
        const bool on = (i == 2 && tape.isPlaying() && ! tape.isRecording()) || (i == 3 && tape.isRecording());
        if (on) { g.setColour (i == 3 ? Theme::orange : Theme::ink); g.fillRect (r); }
        g.setColour (i == 3 ? Theme::orange : Theme::ink);
        g.drawRect (r.toFloat(), 1.5f);
        g.setColour (on ? Theme::paper : i == 3 ? Theme::orange : Theme::ink);
        g.setFont (Theme::mono (11.0f, true));
        g.drawText (labels[i], r, juce::Justification::centred);
    }
    auto b = bounceArea();
    g.setColour (Theme::ink);
    g.fillRect (b);
    g.setColour (Theme::paper);
    g.setFont (Theme::mono (11.0f));
    g.drawText (bouncing.load() ? "BOUNCING..." : "BOUNCE TO WAV", b, juce::Justification::centred);
    g.setColour (Theme::grey);
    g.setFont (Theme::mono (9.0f));
    g.drawFittedText (tape.isFull() ? juce::String ("TAPE FULL") : status, 16, 160, 222, 26, juce::Justification::topLeft, 2);

    // strips
    const auto longest = juce::jmax ((juce::int64) 1, tape.getLongest(), tape.getPosition());
    for (int t = 0; t < FourTrack::numTracks; ++t)
    {
        auto s = strip (t);
        g.setColour (Theme::rule);
        g.fillRect (s.getX(), s.getY() + 8, 1, s.getHeight() - 16);
        g.setColour (Theme::ink);
        g.setFont (Theme::mono (13.0f, true));
        g.drawText (juce::String (t + 1), s.getX() + 12, s.getY() + 8, 20, 22, juce::Justification::centredLeft);
        // its meter
        g.setColour (Theme::rule);
        g.fillRect (s.getX() + 34, s.getY() + 14, 30, 10);
        g.setColour (meter[t] > 0.95f ? Theme::orange : Theme::ink);
        g.fillRect (s.getX() + 34, s.getY() + 14, juce::roundToInt (30 * juce::jlimit (0.0f, 1.0f, std::sqrt (meter[t]))), 10);

        auto seg = [&] (juce::Rectangle<int> r, const juce::String& text, bool on, juce::Colour c)
        {
            if (on) { g.setColour (c); g.fillRect (r); }
            g.setColour (on ? c : Theme::ink);
            g.drawRect (r.toFloat(), 1.2f);
            g.setColour (on ? Theme::paper : Theme::ink);
            g.setFont (Theme::mono (10.0f, true));
            g.drawText (text, r, juce::Justification::centred);
        };
        const char* src[] = { "IN: A", "IN: B", "IN: AB" };
        seg (srcArea (t), src[tape.getSource (t)], false, Theme::ink);
        seg (armArea (t), juce::String::fromUTF8 ("\xe2\x97\x8f"), tape.isArmed (t), Theme::orange);
        seg (muteArea (t), "M", tape.isMuted (t), Theme::ink);
        seg (soloArea (t), "S", tape.isSoloed (t), juce::Colour (0xffe0b000));

        // knob labels
        g.setColour (Theme::grey);
        g.setFont (Theme::mono (9.0f));
        auto& k = knobs[(size_t) t];
        const char* names[] = { "HI", "MID", "LOW", "PAN", "VOL" };
        int i = 0;
        for (auto* sl : { &k.hi, &k.mid, &k.low, &k.pan, &k.vol })
            g.drawText (names[i++], sl->getX() - 6, sl->getY() - 13, sl->getWidth() + 12, 12, juce::Justification::centred);

        // what's on the track, and the tape head
        auto v = viewArea (t);
        g.setColour (Theme::paper2);
        g.fillRect (v);
        const auto len = tape.getLength (t);
        if (len > 0)
        {
            g.setColour (tape.isArmed (t) ? Theme::orange : Theme::ink);
            const int cols = v.getWidth();
            for (int x = 0; x < cols; ++x)
            {
                const auto f0 = (juce::int64) ((double) x / cols * (double) longest);
                const auto f1 = (juce::int64) ((double) (x + 1) / cols * (double) longest);
                int pk = 0;
                for (auto f = f0; f < juce::jmax (f1, f0 + 1); f += FourTrack::overviewFrames)
                    pk = juce::jmax (pk, (int) tape.overview (t, (int) (f / FourTrack::overviewFrames)));
                const int hgt = juce::jmax (pk > 0 ? 1 : 0, pk * (v.getHeight() - 2) / 255);
                g.fillRect (v.getX() + x, v.getCentreY() - hgt / 2, 1, juce::jmax (hgt, 0));
            }
        }
        const int head = v.getX() + (int) ((double) tape.getPosition() / (double) longest * v.getWidth());
        g.setColour (Theme::orange);
        g.fillRect (juce::jmin (head, v.getRight() - 1), v.getY(), 1, v.getHeight());
    }
}

void TapePanel::mouseDown (const juce::MouseEvent& e)
{
    bpmAtDrag = tape.clickBpm.load();
    if (bpmArea().contains (e.getPosition())) setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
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
    else if (button (0).contains (p)) tape.rewind();
    else if (button (1).contains (p)) { if (! tape.isPlaying()) tape.rewind(); tape.stop(); }
    else if (button (2).contains (p)) tape.play();
    else if (button (3).contains (p))
    {
        bool any = false;
        for (int t = 0; t < FourTrack::numTracks; ++t) any = any || tape.isArmed (t);
        if (! any) { status = "ARM A TRACK FIRST (THE DOT)"; return; }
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
            if (srcArea (t).contains (p)) tape.setSource (t, (tape.getSource (t) + 1) % 3);
            else if (armArea (t).contains (p)) tape.setArmed (t, ! tape.isArmed (t));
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
