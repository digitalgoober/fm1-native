#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Theme.h"

// the small rotary knobs of the app's 4-track and FX: an orange arc round a black cap
struct KnobLook : public juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float d = juce::jmin (r.getWidth(), r.getHeight());
        auto c = r.withSizeKeepingCentre (d, d);
        g.setColour (Theme::rule);
        juce::Path track;
        track.addCentredArc (c.getCentreX(), c.getCentreY(), d / 2, d / 2, 0, a0, a1, true);
        g.strokePath (track, juce::PathStrokeType (2.5f));
        // a bipolar knob (EQ, pan) fills from its centre
        const bool bipolar = s.getMinimum() < 0.0;
        const float from = bipolar ? (a0 + a1) * 0.5f : a0, to = a0 + pos * (a1 - a0);
        juce::Path val;
        val.addCentredArc (c.getCentreX(), c.getCentreY(), d / 2, d / 2, 0, juce::jmin (from, to), juce::jmax (from, to), true);
        g.setColour (Theme::orange);
        g.strokePath (val, juce::PathStrokeType (2.5f));
        g.setColour (Theme::ink);
        g.fillEllipse (c.reduced (d * 0.18f));
        g.setColour (Theme::paper);
        const auto cx = c.getCentreX(), cy = c.getCentreY(), rr = d * 0.28f;
        g.drawLine (cx, cy, cx + rr * std::sin (to), cy - rr * std::cos (to), 1.8f);
    }
};

