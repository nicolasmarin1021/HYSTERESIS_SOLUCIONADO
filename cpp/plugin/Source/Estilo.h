// Estilo.h - apariencia: una hoja de datos de materiales magneticos (papel, cuadricula y tinta)
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "Texto.h"

namespace color
{
inline const juce::Colour papel  { 0xfff3f0e7 };
inline const juce::Colour hoja   { 0xfffbfaf5 };
inline const juce::Colour tinta  { 0xff22282c };
inline const juce::Colour suave  { 0xff5f666a };
inline const juce::Colour mayor  { 0xffbfccd0 };
inline const juce::Colour menor  { 0xffe1e7e7 };
inline const juce::Colour cobre  { 0xffb04a22 };
inline const juce::Colour azul   { 0xff2f5d73 };
} // namespace color

inline juce::Font letra (float alto, bool gruesa = false)
{
   #if JUCE_WINDOWS
    static const juce::String familia ("Bahnschrift");
   #elif JUCE_MAC
    static const juce::String familia ("DIN Alternate");
   #else
    static const juce::String familia (juce::Font::getDefaultSansSerifFontName());
   #endif
    return juce::Font (juce::FontOptions (familia, alto, gruesa ? juce::Font::bold : juce::Font::plain));
}

class Estilo final : public juce::LookAndFeel_V4
{
public:
    Estilo()
    {
        setColour (juce::Label::textColourId, color::tinta);
        setColour (juce::Slider::textBoxTextColourId, color::tinta);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId, color::cobre.withAlpha (0.25f));
        setColour (juce::TextEditor::textColourId, color::tinta);
        setColour (juce::TextEditor::backgroundColourId, color::hoja);
        setColour (juce::TextEditor::highlightedTextColourId, color::tinta);
        setColour (juce::TextEditor::highlightColourId, color::cobre.withAlpha (0.25f));
        setColour (juce::TextEditor::focusedOutlineColourId, color::cobre);
        setColour (juce::CaretComponent::caretColourId, color::cobre);
        setColour (juce::ComboBox::backgroundColourId, color::hoja);
        setColour (juce::ComboBox::textColourId, color::tinta);
        setColour (juce::ComboBox::outlineColourId, color::mayor);
        setColour (juce::ComboBox::focusedOutlineColourId, color::cobre);
        setColour (juce::ComboBox::arrowColourId, color::tinta);
        setColour (juce::PopupMenu::backgroundColourId, color::hoja);
        setColour (juce::PopupMenu::textColourId, color::tinta);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, color::cobre);
        setColour (juce::PopupMenu::highlightedTextColourId, color::hoja);
        setColour (juce::ToggleButton::textColourId, color::tinta);
        setColour (juce::ToggleButton::tickColourId, color::cobre);
        setColour (juce::TooltipWindow::backgroundColourId, color::tinta);
        setColour (juce::TooltipWindow::textColourId, color::papel);
        setColour (juce::TooltipWindow::outlineColourId, color::tinta);
    }

    juce::Font getLabelFont (juce::Label& l) override               { return l.getFont(); }
    juce::Font getComboBoxFont (juce::ComboBox&) override           { return letra (14.0f); }
    juce::Font getPopupMenuFont() override                          { return letra (15.0f); }

    juce::Label* createSliderTextBox (juce::Slider& s) override
    {
        auto* l = LookAndFeel_V4::createSliderTextBox (s);
        l->setFont (letra (14.0f));
        l->setColour (juce::Label::outlineWhenEditingColourId, color::cobre);
        return l;
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto zona = juce::Rectangle<int> (x, y, w, h).toFloat();
        const auto c = zona.getCentre();
        const float r = juce::jmin (zona.getWidth(), zona.getHeight()) * 0.5f - 7.0f;
        const float a = a0 + pos * (a1 - a0);
        const float opaco = s.isEnabled() ? 1.0f : 0.4f;

        // escala, como la de un instrumento
        for (int i = 0; i <= 10; ++i)
        {
            const float q = a0 + float (i) * 0.1f * (a1 - a0);
            const float largo = i % 5 == 0 ? 5.0f : 3.0f;
            g.setColour ((i % 5 == 0 ? color::suave : color::mayor).withMultipliedAlpha (opaco));
            g.drawLine ({ c.getPointOnCircumference (r + 1.5f, q), c.getPointOnCircumference (r + 1.5f + largo, q) }, 1.0f);
        }
        const float ra = r - 2.5f;
        juce::Path fondo, valor;
        fondo.addCentredArc (c.x, c.y, ra, ra, 0.0f, a0, a1, true);
        g.setColour (color::mayor.withMultipliedAlpha (opaco));
        g.strokePath (fondo, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));
        // los controles con signo (dB) se leen desde el cero
        const double lo = s.getMinimum(), hi = s.getMaximum();
        const float desde = (lo < 0.0 && hi > 0.0) ? a0 + float (s.valueToProportionOfLength (0.0)) * (a1 - a0) : a0;
        valor.addCentredArc (c.x, c.y, ra, ra, 0.0f, juce::jmin (desde, a), juce::jmax (desde, a), true);
        g.setColour (color::cobre.withMultipliedAlpha (opaco));
        g.strokePath (valor, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::butt));

        const float rb = r - 7.0f;
        g.setColour (color::tinta.withMultipliedAlpha (opaco));
        g.fillEllipse (juce::Rectangle<float> (2 * rb, 2 * rb).withCentre (c));
        g.setColour (color::papel);
        g.drawLine ({ c.getPointOnCircumference (rb * 0.35f, a), c.getPointOnCircumference (rb - 2.0f, a) }, 2.2f);
        if (s.hasKeyboardFocus (true))
        {
            g.setColour (color::cobre);
            g.drawEllipse (juce::Rectangle<float> (2 * rb + 3, 2 * rb + 3).withCentre (c), 1.2f);
        }
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool encima, bool) override
    {
        const auto zona = b.getLocalBounds().toFloat();
        const auto caja = juce::Rectangle<float> (28.0f, 14.0f).withCentre ({ 15.0f, zona.getCentreY() });
        const bool si = b.getToggleState();
        g.setColour (si ? color::cobre : color::hoja);
        g.fillRoundedRectangle (caja, 7.0f);
        g.setColour (si ? color::cobre : (encima ? color::tinta : color::suave));
        g.drawRoundedRectangle (caja, 7.0f, 1.2f);
        g.setColour (si ? color::hoja : color::suave);
        g.fillEllipse (juce::Rectangle<float> (9.0f, 9.0f).withCentre ({ si ? caja.getRight() - 7.0f : caja.getX() + 7.0f, caja.getCentreY() }));
        g.setColour (color::tinta);
        g.setFont (letra (14.0f));
        g.drawText (b.getButtonText(), zona.withTrimmedLeft (33.0f), juce::Justification::centredLeft, false);
        if (b.hasKeyboardFocus (true)) { g.setColour (color::cobre);  g.drawRoundedRectangle (caja.expanded (2.5f), 9.0f, 1.0f); }
    }

    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& b) override
    {
        const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
        g.setColour (color::hoja);
        g.fillRect (r);
        g.setColour (b.hasKeyboardFocus (true) ? color::cobre : color::suave);
        g.drawRect (r, 1.0f);
        juce::Path p;
        const float cx = float (w) - 13.0f, cy = float (h) * 0.5f;
        p.addTriangle (cx - 4.0f, cy - 2.0f, cx + 4.0f, cy - 2.0f, cx, cy + 3.0f);
        g.setColour (color::tinta);
        g.fillPath (p);
    }
    void positionComboBoxText (juce::ComboBox& b, juce::Label& l) override
    {
        l.setBounds (4, 1, b.getWidth() - 26, b.getHeight() - 2);
        l.setFont (getComboBoxFont (b));
    }
};
