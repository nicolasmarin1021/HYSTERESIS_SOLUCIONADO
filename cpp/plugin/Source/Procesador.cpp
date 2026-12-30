#include "Procesador.h"
#include "Editor.h"

Procesador::Procesador()
    : AudioProcessor (BusesProperties().withInput  ("Entrada", juce::AudioChannelSet::stereo(), true)
                                       .withOutput ("Salida",  juce::AudioChannelSet::stereo(), true)),
      estado (*this, nullptr, "TrafoJA", parametros::crea()),
      lector (estado)
{
    for (int i = 0; i < factores; ++i)
        sobre[size_t (i)] = std::make_unique<juce::dsp::Oversampling<double>> (
            size_t (2), size_t (i), juce::dsp::Oversampling<double>::filterHalfBandFIREquiripple, true, true);
    estado.addParameterListener (id::sobremuestreo, this);
}

Procesador::~Procesador()
{
    estado.removeParameterListener (id::sobremuestreo, this);
    cancelPendingUpdate();
}

bool Procesador::isBusesLayoutSupported (const BusesLayout& l) const
{
    const auto e = l.getMainInputChannelSet(), s = l.getMainOutputChannelSet();
    return e == s && (s == juce::AudioChannelSet::mono() || s == juce::AudioChannelSet::stereo());
}

void Procesador::prepareToPlay (double fs, int bloque)
{
    listo = false;
    frecuencia = fs;
    bloqueMax = juce::jmax (16, bloque);
    int latMax = 0;
    for (int i = 0; i < factores; ++i)
    {
        sobre[size_t (i)]->initProcessing (size_t (bloqueMax));
        sobre[size_t (i)]->reset();
        latencias[size_t (i)] = juce::roundToInt (sobre[size_t (i)]->getLatencyInSamples());
        latMax = juce::jmax (latMax, latencias[size_t (i)]);
    }
    trabajo.setSize (2, bloqueMax);
    retardo.setSize (2, bloqueMax + latMax + 1);
    intercalado.assign (size_t (bloqueMax) * size_t (2 << (factores - 1)), 0.0);
    factorActual = -1;                                   // obliga a preparar la cadena en el primer bloque
    reset();
    setLatencySamples (latencias[size_t (lector.sobremuestreo())]);
    listo = true;
}

void Procesador::reset()
{
    for (auto& s : sobre) s->reset();
    retardo.clear();
    posRetardo = 0;
    factorActual = -1;
    puente = -1.0;                                       // el primer bloque entra sin fundido
}

void Procesador::parameterChanged (const juce::String&, float)  { triggerAsyncUpdate(); }
void Procesador::handleAsyncUpdate()
{
    if (listo.load()) setLatencySamples (latencias[size_t (lector.sobremuestreo())]);
}

template <typename T>
void Procesador::procesa (juce::AudioBuffer<T>& b, bool puenteado)
{
    const juce::ScopedNoDenormals sinDenormales;
    const int n = b.getNumSamples();
    const int canales = juce::jmin (2, getTotalNumInputChannels(), b.getNumChannels());
    for (int c = getTotalNumInputChannels(); c < b.getNumChannels(); ++c) b.clear (c, 0, n);
    if (! listo.load() || canales == 0 || n == 0) return;

    const int f = lector.sobremuestreo();
    if (puente < 0.0) { puente = puenteado ? 1.0 : 0.0;  espera = 0; }
    const bool activo = ! puenteado || puente < 1.0;     // puenteado del todo no gasta procesador
    if (! activo)
        factorActual = -1;
    else if (f != factorActual)
    {
        factorActual = f;
        sobre[size_t (f)]->reset();
        cadena.prepara (frecuencia * double (1 << f));    // entra con un fundido corto
        espera = puente > 0.0 ? latencias[size_t (f)] + 64 : 0;
    }
    cadena.ajusta (lector.ajustes());
    auto& os = *sobre[size_t (f)];
    const int lat = latencias[size_t (f)], largo = retardo.getNumSamples();
    const bool dibuja = ventanaAbierta.load (std::memory_order_relaxed);
    const double dp = 1.0 / (0.005 * frecuencia);
    double picoE = 0.0, picoS = 0.0;

    for (int ini = 0; ini < n; ini += bloqueMax)
    {
        const int m = juce::jmin (bloqueMax, n - ini);
        for (int c = 0; c < 2; ++c)
        {
            const T* x = b.getReadPointer (juce::jmin (c, canales - 1), ini);
            double* w = trabajo.getWritePointer (c);
            double* r = retardo.getWritePointer (c);
            int q = posRetardo;
            for (int i = 0; i < m; ++i)
            {
                double v = double (x[i]);
                if (! (std::abs (v) < 1.0e3)) v = 0.0;    // NaN, Inf o basura
                w[i] = v;
                r[q] = v;
                if (++q == largo) q = 0;
                picoE = juce::jmax (picoE, std::abs (v));
            }
        }

        if (activo)
        {
            juce::dsp::AudioBlock<double> bloque (trabajo.getArrayOfWritePointers(), size_t (2), size_t (m));
            auto arriba = os.processSamplesUp (bloque);
            const int nu = int (arriba.getNumSamples());
            double* const s0 = arriba.getChannelPointer (0);
            double* const s1 = arriba.getChannelPointer (1);
            double* const z = intercalado.data();
            for (int i = 0; i < nu; ++i) { z[2 * i] = s0[i];  z[2 * i + 1] = s1[i]; }

            if (dibuja)
            {
                const int paso = 2 << f;                  // un punto del lazo cada 2 muestras
                for (int i = 0; i < nu; i += paso)
                {
                    cadena.procesa (z + 2 * i, juce::jmin (paso, nu - i));
                    double h[2], g[2];
                    trafo::Carriles<trafo::Par>::guarda (cadena.campoAm(), h);
                    trafo::Carriles<trafo::Par>::guarda (cadena.magnetizacion(), g);
                    traza.escribe (float (h[0]), float (g[0]));
                }
            }
            else
                cadena.procesa (z, nu);

            for (int i = 0; i < nu; ++i) { s0[i] = z[2 * i];  s1[i] = z[2 * i + 1]; }
            os.processSamplesDown (bloque);
        }

        double pu = puente;
        int es = espera;
        for (int c = 0; c < canales; ++c)
        {
            T* y = b.getWritePointer (c, ini);
            const double* w = trabajo.getReadPointer (c);
            const double* r = retardo.getReadPointer (c);
            int q = posRetardo - lat;
            if (q < 0) q += largo;
            pu = puente;  es = espera;
            for (int i = 0; i < m; ++i)
            {
                if (puenteado)    pu = juce::jmin (1.0, pu + dp);
                else if (es > 0)  --es;
                else              pu = juce::jmax (0.0, pu - dp);
                const double v = pu >= 1.0 ? r[q] : w[i] + pu * (r[q] - w[i]);
                if (++q == largo) q = 0;
                y[i] = T (v);
                picoS = juce::jmax (picoS, std::abs (v));
            }
        }
        puente = pu;  espera = es;
        posRetardo = (posRetardo + m) % largo;
    }

    auto sube = [] (std::atomic<float>& p, double v) { if (float (v) > p.load (std::memory_order_relaxed)) p.store (float (v), std::memory_order_relaxed); };
    sube (picoEntrada, picoE);
    sube (picoSalida, picoS);
}

void Procesador::processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&)           { procesa (b, false); }
void Procesador::processBlock (juce::AudioBuffer<double>& b, juce::MidiBuffer&)          { procesa (b, false); }
void Procesador::processBlockBypassed (juce::AudioBuffer<float>& b, juce::MidiBuffer&)   { procesa (b, true); }
void Procesador::processBlockBypassed (juce::AudioBuffer<double>& b, juce::MidiBuffer&)  { procesa (b, true); }

void Procesador::getStateInformation (juce::MemoryBlock& d)
{
    if (auto x = estado.copyState().createXml()) copyXmlToBinary (*x, d);
}
void Procesador::setStateInformation (const void* d, int n)
{
    if (auto x = getXmlFromBinary (d, n); x != nullptr && x->hasTagName (estado.state.getType()))
        estado.replaceState (juce::ValueTree::fromXml (*x));
}

void Procesador::aplicaPreajuste (int i)
{
    const auto& lista = parametros::fabrica();
    if (! juce::isPositiveAndBelow (i, int (lista.size()))) return;
    const auto& p = lista[size_t (i)];
    auto pon = [this] (const char* nombre, float v)
    {
        auto* q = estado.getParameter (nombre);
        q->beginChangeGesture();
        q->setValueNotifyingHost (q->convertTo0to1 (v));
        q->endChangeGesture();
    };
    pon (id::entrada, p.entrada);   pon (id::ms, p.ms);      pon (id::a, p.a);       pon (id::k, p.k);
    pon (id::c, p.c);               pon (id::alfa, p.alfa);  pon (id::area, p.area); pon (id::r1, p.r1);
    pon (id::r2, p.r2);             pon (id::asimetria, p.asimetria);
    pon (id::recorte, p.recorte ? 1.0f : 0.0f);              pon (id::umbral, p.umbral);
}

juce::AudioProcessorEditor* Procesador::createEditor() { return new Editor (*this); }
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Procesador(); }
