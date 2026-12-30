// Texto.h - textos con tildes: juce::String necesita saber que vienen en UTF-8
#pragma once
#include <juce_core/juce_core.h>

inline juce::String u8 (const char* t) { return juce::String (juce::CharPointer_UTF8 (t)); }

/** Numero con decimales fijos. (Con 0 decimales, juce::String los escribe todos.) */
inline juce::String fijo (double v, int decimales)
{
    return decimales > 0 ? juce::String (v, decimales) : juce::String (juce::roundToInt (v));
}
