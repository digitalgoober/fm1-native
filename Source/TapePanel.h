#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "FourTrack.h"

// The 4-track's deck, under the FM-1s in the app: the transport and counter, then four channel strips
// (source A / B / A+B, ARM, MUTE, SOLO, HI / MID / LOW, PAN, VOLUME and what's on the track).
class TapePanel : public juce::Component, private juce::Timer
{
public:
    explicit TapePanel (FourTrack&);
    ~TapePanel() override;
    static constexpr int height = 196;

    std::function<juce::File()> recordingsFolder;    // where bounces go (Settings)

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    std::function<double()> externalBpm;              // the BeatStep Pro's tempo when its clock runs, else 0

private:
    void timerCallback() override;
    void bounce (bool stems);
    juce::Rectangle<int> transportArea() const { return { 0, 0, 250, getHeight() }; }
    juce::Rectangle<int> button (int i) const  { return { 16 + i * 56, 74, 50, 40 }; }     // return, stop, play, rec
    juce::Rectangle<int> bounceArea() const     { return { 16, 126, 218, 30 }; }
    juce::Rectangle<int> clickArea() const      { return { 96, 6, 54, 18 }; }
    juce::Rectangle<int> bpmArea() const        { return { 154, 6, 80, 18 }; }
    juce::Rectangle<int> strip (int t) const;
    juce::Rectangle<int> srcArea (int t) const  { auto s = strip (t); return { s.getX() + 70, s.getY() + 8, 56, 22 }; }
    juce::Rectangle<int> armArea (int t) const  { auto s = strip (t); return { s.getRight() - 96, s.getY() + 8, 28, 22 }; }
    juce::Rectangle<int> muteArea (int t) const { auto s = strip (t); return { s.getRight() - 64, s.getY() + 8, 26, 22 }; }
    juce::Rectangle<int> soloArea (int t) const { auto s = strip (t); return { s.getRight() - 34, s.getY() + 8, 26, 22 }; }
    juce::Rectangle<int> viewArea (int t) const { auto s = strip (t); return { s.getX() + 10, s.getBottom() - 40, s.getWidth() - 20, 30 }; }

    FourTrack& tape;
    struct Knobs { juce::Slider hi, mid, low, pan, vol; };
    std::array<Knobs, FourTrack::numTracks> knobs;
    std::unique_ptr<juce::LookAndFeel_V4> look;
    float meter[FourTrack::numTracks] {};
    juce::String status;
    std::atomic<bool> bouncing { false };
    juce::File lastBounce;
    double bpmAtDrag = 0;
    bool followBsp = true;
};
