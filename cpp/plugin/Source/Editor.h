// Editor.h - ventana del plugin
#pragma once
#include "Estilo.h"
#include "Procesador.h"

/** Perilla con nombre, valor editable y unidad. */
class Perilla final : public juce::Component
{
public:
    Perilla (juce::AudioProcessorValueTreeState&, const char* parametro, const char* nombre, const char* ayuda);
    void resized() override;
    juce::Slider control;
private:
    juce::Label titulo;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> enlace;
};

/** Lazo de histeresis: el de referencia (tinta) y el de la senal que esta sonando (cobre). */
class GraficaLazo final : public juce::Component
{
public:
    void paint (juce::Graphics&) override;
    void fijaReferencia (std::vector<juce::Point<float>> puntos, float alcanceH);
    void fijaSenal (const std::vector<juce::Point<float>>&);
private:
    std::vector<juce::Point<float>> referencia, senal;
    float alcance = 100.0f;
};

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit Editor (Procesador&);
    ~Editor() override;
    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int ancho = 920, alto = 570;

private:
    void timerCallback() override;
    void recalcula();
    static double distorsion (const trafo::Ajustes&, double f);

    /** Todo se dibuja a tamano fijo y se escala con la ventana. */
    struct Lienzo final : juce::Component
    {
        explicit Lienzo (Editor& e) : ed (e) {}
        void paint (juce::Graphics& g) override { ed.pinta (g); }
        Editor& ed;
    };
    void pinta (juce::Graphics&);

    Procesador& proc;
    Estilo estilo;
    Lienzo lienzo { *this };
    GraficaLazo grafica;
    juce::OwnedArray<Perilla> perillas;
    juce::ToggleButton compensar, recorte;
    juce::ComboBox preajustes, sobre;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> enCompensar, enRecorte;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> enSobre;
    juce::TooltipWindow ayudas { this, 600 };

    trafo::Ajustes ultimo;
    bool primera = true;
    unsigned puntosVistos = 0;
    int quieto = 0;
    double corte = 0, fSat = 0, thd[3] {}, acople = 0;
    float nivelE = 0, nivelS = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
};
