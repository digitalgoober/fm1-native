#pragma once
#include <juce_graphics/juce_graphics.h>

// M-VAVE's stock FM-1 finishes. The solid colours are one colour all over, buttons and keys included;
// the two-tone ones have a white or black body with coloured keys and buttons. Knobs are black on all.
struct Skin
{
    const char* name;
    juce::Colour body, keys, buttons, ink;   // ink: the button labels and the screws
};

inline const std::array<Skin, 7>& stockSkins()
{
    static const std::array<Skin, 7> s { {
        { "Black",       juce::Colour (0xff2a2d2f), juce::Colour (0xff34373a), juce::Colour (0xff3a3d40), juce::Colour (0xffd8d8d4) },
        { "Purple",      juce::Colour (0xffb77dcc), juce::Colour (0xffbf88d3), juce::Colour (0xffc694d8), juce::Colour (0xff3a2244) },
        { "Orange",      juce::Colour (0xfff0561a), juce::Colour (0xffee5a20), juce::Colour (0xfff46a30), juce::Colour (0xff3a1a0c) },
        { "Black-Green", juce::Colour (0xff25282a), juce::Colour (0xff72d4c5), juce::Colour (0xff72d4c5), juce::Colour (0xff10302c) },
        { "Cool Gray",   juce::Colour (0xffd9d4cd), juce::Colour (0xffdfdad3), juce::Colour (0xffe6e1da), juce::Colour (0xff3a3632) },
        { "White-Blue",  juce::Colour (0xffeeeeea), juce::Colour (0xff6588aa), juce::Colour (0xff6588aa), juce::Colour (0xfff4f6f8) },
        { "Pink",        juce::Colour (0xffd04a7e), juce::Colour (0xffd65688), juce::Colour (0xffdc6893), juce::Colour (0xff3a1022) },
    } };
    return s;
}

inline const Skin& skinAt (int i) { return stockSkins()[(size_t) juce::jlimit (0, 6, i)]; }
