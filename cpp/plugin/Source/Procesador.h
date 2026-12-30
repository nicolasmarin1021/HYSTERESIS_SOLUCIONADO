// Procesador.h - une JUCE con el nucleo de audio
#pragma once
#include "Parametros.h"
#include <juce_dsp/juce_dsp.h>
#include <array>
#include <atomic>

/** Puntos (H, M) para dibujar el lazo. Los escribe el audio y los lee la ventana. */
class TrazaLazo
{
public:
    static constexpr int n = 4096;
    void escribe (float h, float m) noexcept
    {
        const auto i = pos.load (std::memory_order_relaxed);
        hs[size_t (i & (n - 1))].store (h, std::memory_order_relaxed);
        ms[size_t (i & (n - 1))].store (m, std::memory_order_relaxed);
        pos.store (i + 1, std::memory_order_release);
    }
    /** Copia los ultimos puntos, del mas viejo al mas nuevo. Devuelve cuantos se han escrito en total. */
    unsigned lee (std::vector<juce::Point<float>>& dest, int cuantos) const
    {
        const auto fin = pos.load (std::memory_order_acquire);
        const int m = int (std::min<unsigned> (fin, unsigned (std::min (cuantos, n))));
        dest.resize (size_t (m));
        for (int j = 0; j < m; ++j)
        {
            const auto i = size_t ((fin - unsigned (m - j)) & (n - 1));
            dest[size_t (j)] = { hs[i].load (std::memory_order_relaxed), ms[i].load (std::memory_order_relaxed) };
        }
        return fin;
    }
private:
    std::array<std::atomic<float>, size_t (n)> hs {}, ms {};
    std::atomic<unsigned> pos { 0 };
};

class Procesador final : public juce::AudioProcessor,
                         private juce::AudioProcessorValueTreeState::Listener,
                         private juce::AsyncUpdater
{
public:
    Procesador();
    ~Procesador() override;

    void prepareToPlay (double fs, int bloque) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlock (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<double>&, juce::MidiBuffer&) override;
    bool supportsDoublePrecisionProcessing() const override { return true; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                     { return true; }

    const juce::String getName() const override         { return JucePlugin_Name; }
    bool acceptsMidi() const override                   { return false; }
    bool producesMidi() const override                  { return false; }
    double getTailLengthSeconds() const override        { return 0.2; }
    int getNumPrograms() override                       { return 1; }
    int getCurrentProgram() override                    { return 0; }
    void setCurrentProgram (int) override               {}
    const juce::String getProgramName (int) override    { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    void aplicaPreajuste (int indice);

    juce::AudioProcessorValueTreeState estado;
    parametros::Lector lector;
    TrazaLazo traza;
    std::atomic<bool> ventanaAbierta { false };                     // sin ventana no se guarda el lazo
    std::atomic<float> picoEntrada { 0.0f }, picoSalida { 0.0f };   // la ventana los pone en cero al leer

private:
    template <typename T> void procesa (juce::AudioBuffer<T>&, bool puenteado);
    void parameterChanged (const juce::String&, float) override;
    void handleAsyncUpdate() override;

    static constexpr int factores = 4;                  // 1x, 2x, 4x, 8x
    std::array<std::unique_ptr<juce::dsp::Oversampling<double>>, factores> sobre;
    std::array<int, factores> latencias {};
    int factorActual = -1;
    std::atomic<bool> listo { false };

    trafo::Cadena cadena;
    juce::AudioBuffer<double> trabajo;                  // toda la memoria se reserva en prepareToPlay
    std::vector<double> intercalado;
    juce::AudioBuffer<double> retardo;                  // la entrada, para el puenteo (con la misma latencia)
    int posRetardo = 0, bloqueMax = 0;
    double puente = -1.0;                               // 0: activo; 1: puenteado; entre los dos, fundido de 5 ms
    int espera = 0;                                     // muestras que faltan para llenar los filtros al volver
    double frecuencia = 48000.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Procesador)
};
