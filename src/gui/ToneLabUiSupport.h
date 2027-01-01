// Display adapters: keep plugin identity, serialized IDs and host parameters intact.
#pragma once
#include <pch.h>
#include "gui/ToneLabUiText.h"
namespace ToneLabUi
{
inline juce::String string (std::string_view str) { return juce::String::fromUTF8 (str.data(), static_cast<int> (str.size())); }
inline juce::String label (const juce::String& str) { return string (ToneLabText::label (str.toStdString())); }
inline juce::String processor (const juce::String& str) { return string (ToneLabText::processorLabel (str.toStdString())); }
inline ToneLabText::Category category (const juce::String& str) { return ToneLabText::categoryFor (str.toStdString()); }
inline juce::StringArray choices (const juce::StringArray& source)
{
    juce::StringArray result;
    for (const auto& value : source) result.add (label (value));
    return result;
}
// Use native Japanese fonts on Windows, rather than relying on glyph fallback from a Latin font.
inline juce::Font font (float height, bool bold = false)
{
#if JUCE_WINDOWS
    return juce::Font (juce::String ("Yu Gothic UI"), juce::jmax (8.0f, height), bold ? juce::Font::bold : juce::Font::plain);
#else
    return juce::Font (juce::String ("Noto Sans CJK JP"), juce::jmax (8.0f, height), bold ? juce::Font::bold : juce::Font::plain);
#endif
}
inline juce::Colour powerOn() { return juce::Colour (0xFFE9B34C); }
inline juce::Colour powerOff() { return juce::Colour (0xFFB9C0C7); }
}
