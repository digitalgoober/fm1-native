#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "FourTrack.h"

// The 4-track, its own view in the app, drawn like a cassette portastudio: the tape deck on top
// (cassette window with turning reels, the counter, the transport keys, the click and the bounce),
// then four vertical channel strips (input, REC arm, HI / MID / LOW, PAN, a fader beside an LED meter,
// MUTE and SOLO) and a stereo master meter. Drawn at 1240 x 720 and scaled by the app like the FM-1s.
class TapePanel : public juce::Component, private juce::Timer
{
public:
    explicit TapePanel (FourTrack&);
    ~TapePanel() override;
    static constexpr int baseW = 1240, baseH = 720;

    std::function<juce::File()> recordingsFolder;    // where bounces go (Settings)
    std::function<double()> externalBpm;              // the BeatStep Pro's tempo when its clock runs, else 0

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;

private:
    void timerCallback() override;
    void bounce (bool stems);
    void drawDeck (juce::Graphics&);
    void drawReel (juce::Graphics&, juce::Point<float> c, float tapeR, float angle);
    void drawStrip (juce::Graphics&, int t);
    void drawMeter (juce::Graphics&, juce::Rectangle<float>, float level);
    void drawKey (juce::Graphics&, juce::Rectangle<int>, const juce::String&, bool down, juce::Colour led);

    // the deck
    juce::Rectangle<int> deckArea() const      { return { 20, 16, 1200, 250 }; }
    juce::Rectangle<int> cassette() const       { return { 44, 40, 520, 202 }; }
    juce::Rectangle<int> key (int i) const      { return { 610 + i * 104, 150, 96, 84 }; }     // return, stop, play, rec
    juce::Rectangle<int> clickArea() const      { return { 1036, 46, 76, 30 }; }
    juce::Rectangle<int> bpmArea() const        { return { 1116, 46, 84, 30 }; }
    juce::Rectangle<int> bounceArea() const     { return { 1036, 84, 164, 30 }; }

    // the strips
    juce::Rectangle<int> strip (int t) const    { return { 20 + t * 230, 282, 222, 422 }; }
    juce::Rectangle<int> masterArea() const     { return { 950, 282, 270, 422 }; }
    juce::Rectangle<int> srcButton (int t, int s) const { auto r = strip (t); return { r.getX() + 52 + s * 50, r.getY() + 12, 46, 24 }; }
    juce::Rectangle<int> armArea (int t) const  { auto r = strip (t); return { r.getX() + 12, r.getY() + 46, 94, 26 }; }
    juce::Rectangle<int> muteArea (int t) const { auto r = strip (t); return { r.getX() + 112, r.getY() + 46, 46, 26 }; }
    juce::Rectangle<int> soloArea (int t) const { auto r = strip (t); return { r.getX() + 164, r.getY() + 46, 46, 26 }; }
    juce::Rectangle<int> meterArea (int t) const { auto r = strip (t); return { r.getX() + 184, r.getY() + 96, 20, 300 }; }

    FourTrack& tape;
    struct Strip { juce::Slider hi, mid, low, pan, vol; };
    std::array<Strip, FourTrack::numTracks> strips;
    std::unique_ptr<juce::LookAndFeel_V4> knobLook, faderLook;
    float meter[FourTrack::numTracks] {}, master[2] {};
    float reelAngle = 0;
    juce::String status;
    std::atomic<bool> bouncing { false };
    juce::File lastBounce;
    double bpmAtDrag = 0;
    bool followBsp = true;
    int keyHeld = -1;
};
