#pragma once
#include <juce_graphics/juce_graphics.h>

// White, black and orange: the plugin's frame; the FM-1 itself is drawn in PanelComponent.
namespace Theme
{
    const juce::Colour paper   { 0xfff4f3ef };
    const juce::Colour paper2  { 0xffe9e8e4 };
    const juce::Colour ink     { 0xff111111 };
    const juce::Colour grey    { 0xff4f4f4f };   // secondary text, dark enough to read small
    const juce::Colour rule    { 0xffd3d1ca };
    const juce::Colour orange  { 0xffff5a1f };
    const juce::Colour orangeSoft { 0xffffb08f };

    inline juce::Font mono (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), size, bold ? juce::Font::bold : juce::Font::plain));
    }
    inline juce::Font sans (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }
}
