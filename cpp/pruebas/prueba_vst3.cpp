// prueba_vst3.cpp - carga el .vst3 ya compilado, como lo haria un programa de audio, y lo prueba.
//   prueba_vst3 "C:/ruta/Trafo JA.vst3"       devuelve 0 si todo pasa
#include <juce_audio_processors/juce_audio_processors.h>
#include "Espectro.h"
#include "Cadena.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <limits>

using Buf = juce::AudioBuffer<float>;
static int fallas = 0;
static void revisa (bool ok, const juce::String& t, const juce::String& valor)
{
    std::printf ("  [%s] %-70s %s\n", ok ? " OK  " : "FALLA", t.toRawUTF8(), valor.toRawUTF8());
    if (! ok) ++fallas;
}
static void bombea (int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil (ms); }

struct Equipo
{
    std::unique_ptr<juce::AudioPluginInstance> p;
    juce::AudioProcessorParameter* param (const juce::String& nombre) const
    {
        for (auto* q : p->getParameters()) if (q->getName (64) == nombre) return q;
        std::printf ("  no existe el parametro '%s'\n", nombre.toRawUTF8());  ++fallas;  return nullptr;
    }
    void pon (const juce::String& nombre, const juce::String& texto) const
    {
        if (auto* q = param (nombre)) q->setValueNotifyingHost (q->getValueForText (texto));
    }
    void pon01 (const juce::String& nombre, float v) const { if (auto* q = param (nombre)) q->setValueNotifyingHost (v); }
    void prepara (double fs, int bloque) const
    {
        p->releaseResources();
        p->setRateAndBufferSizeDetails (fs, bloque);
        p->prepareToPlay (fs, bloque);
    }
    /** Procesa toda la senal en bloques. */
    std::vector<double> corre (const std::vector<double>& x, int bloque, int canales = 2, int canal = 0) const
    {
        std::vector<double> y (x.size());
        Buf b (canales, bloque);  juce::MidiBuffer m;
        for (size_t i = 0; i < x.size(); i += size_t (bloque))
        {
            const int n = int (std::min (x.size() - i, size_t (bloque)));
            b.setSize (canales, n, false, false, true);
            for (int c = 0; c < canales; ++c) for (int k = 0; k < n; ++k) b.setSample (c, k, float (x[i + size_t (k)]));
            p->processBlock (b, m);
            for (int k = 0; k < n; ++k) y[i + size_t (k)] = double (b.getSample (canal, k));
        }
        return y;
    }
};
static bool finito (const std::vector<double>& y) { for (double v : y) if (! std::isfinite (v)) return false;  return true; }
static double dif (const std::vector<double>& a, const std::vector<double>& b)
{
    double d = 0;  for (size_t i = 0; i < std::min (a.size(), b.size()); ++i) d = std::max (d, std::fabs (a[i] - b[i]));  return d;
}
static std::vector<double> ruido (int n, double amp, int semilla = 5)
{
    juce::Random r (semilla);  std::vector<double> x (static_cast<size_t> (n));  double z = 0;
    for (auto& v : x) { z = 0.97 * z + 0.25 * (2.0 * r.nextDouble() - 1.0);  v = float (amp * z); }
    return x;
}

int main (int argc, char** argv)
{
    const juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 2) { std::printf ("Uso: prueba_vst3 \"ruta/Trafo JA.vst3\"\n");  return 2; }
    const juce::String ruta (juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (juce::CharPointer_UTF8 (argv[1]))).getFullPathName());

    juce::VST3PluginFormat formato;
    juce::OwnedArray<juce::PluginDescription> tipos;
    formato.findAllTypesForFile (tipos, ruta);
    std::printf ("\n1. Carga\n");
    revisa (tipos.size() == 1, "el archivo contiene un plugin", juce::String (tipos.size()));
    if (tipos.isEmpty()) return 1;
    const auto desc = *tipos[0];
    std::printf ("         %s | %s | %s | %d entradas, %d salidas\n", desc.name.toRawUTF8(), desc.category.toRawUTF8(), desc.version.toRawUTF8(), desc.numInputChannels, desc.numOutputChannels);
    auto nuevo = [&]
    {
        juce::String e;  Equipo q;  q.p = formato.createInstanceFromDescription (desc, 48000.0, 512, e);
        if (q.p == nullptr) { std::printf ("  no se pudo crear: %s\n", e.toRawUTF8());  std::exit (1); }
        return q;
    };
    auto q = nuevo();
    revisa (q.p != nullptr, "se puede crear", "");
    int propios = 0;  for (auto* a : q.p->getParameters()) if (! a->getName (64).containsIgnoreCase ("MIDI")) ++propios;
    std::printf ("         parametros: %d\n", propios);

    std::printf ("\n2. Frecuencias de muestreo y tamanos de bloque\n");
    for (double fs : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        const auto x = ruido (24000, 0.8);
        q.prepara (fs, 512);
        const auto ref = q.corre (x, 512);
        double peor = 0;  bool fin = finito (ref);
        for (int b : { 1, 37, 64, 480, 1024, 4096 })
        {
            q.prepara (fs, b);
            const auto y = q.corre (x, b);
            peor = std::max (peor, dif (y, ref));  fin = fin && finito (y);
        }
        revisa (fin && peor < 1e-6, juce::String (fs / 1000.0, 1) + " kHz: mismo resultado con bloques de 1 a 4096", "diferencia " + juce::String (peor, 9));
    }

    std::printf ("\n3. Latencia y senal limpia\n");
    for (int f = 0; f < 4; ++f)
    {
        q.pon01 ("Sobremuestreo", float (f) / 3.0f);
        q.pon01 ("Bypass", 1);
        q.prepara (48000, 256);  q.corre (ruido (2048, 0.1), 256);  bombea (30);  q.prepara (48000, 256);
        const int lat = q.p->getLatencySamples();
        const auto x = ruido (12000, 0.5);
        auto y = q.corre (x, 256);
        double d = 0;  for (size_t i = size_t (lat); i < y.size(); ++i) d = std::max (d, std::fabs (y[i] - x[i - size_t (lat)]));
        revisa (d < 1e-6, juce::String (1 << f) + "x: desactivado (Bypass) sale la entrada retrasada " + juce::String (lat) + " muestras", "diferencia " + juce::String (d, 9));
        // con el transformador: la correlacion debe tener el maximo en la misma latencia
        q.pon01 ("Bypass", 0);  q.prepara (48000, 256);
        y = q.corre (ruido (12000, 0.01), 256);
        const auto x2 = ruido (12000, 0.01);
        int mejor = -1;  double mc = -1;
        for (int l = std::max (0, lat - 20); l <= lat + 20; ++l)
        {
            double c = 0;  for (size_t i = 2000; i < 11000; ++i) c += y[i] * x2[i - size_t (l)];
            if (c > mc) { mc = c;  mejor = l; }
        }
        revisa (mejor == lat, juce::String (1 << f) + "x: la senal procesada llega con esa misma latencia", juce::String (mejor));
    }

    std::printf ("\n4. Sonido (48 kHz, 4x)\n");
    q.pon01 ("Sobremuestreo", 2.0f / 3.0f);
    auto tono = [&] (const Equipo& e, double f, double amp, double fs = 48000.0)
    {
        const int N = 1 << 15;  int k0 = int (std::lround (f * N / fs));  if (k0 % 2 == 0) ++k0;
        std::vector<double> x (size_t (2 * N));
        for (int i = 0; i < 2 * N; ++i) x[size_t (i)] = amp * std::sin (2 * trafo::kPi * double (k0) * (i % N) / N);
        const auto y = e.corre (x, 512);
        return espectro::mide (std::vector<double> (y.end() - N, y.end()), k0, fs);
    };
    for (double f : { 100.0, 1000.0, 10000.0, 18000.0 })
    {
        q.prepara (48000, 512);
        const double g = espectro::dB (tono (q, f, 0.001).fund / 0.001);
        revisa (std::fabs (g) < (f < 200 ? 0.1 : 0.05), "ganancia a -60 dBFS y " + juce::String (f, 0) + " Hz", juce::String (g, 3) + " dB");
    }
    // la mezcla no debe comerse los agudos (senal limpia y procesada en fase), ni el recorte apagarlos
    for (int rec = 0; rec < 2; ++rec) for (int f = 0; f < 4; ++f)
    {
        q.pon01 ("Sobremuestreo", float (f) / 3.0f);  q.pon01 ("Recorte del amplificador", float (rec));
        juce::String t;  double peor = 0;
        for (const char* mz : { "0", "50", "100" })
        {
            q.pon ("Mezcla", mz);  q.prepara (48000, 512);
            const double g = espectro::dB (tono (q, 18000, 0.001).fund / 0.001);
            t << juce::String (g, 3) << "  ";  peor = std::max (peor, std::fabs (g));
        }
        revisa (peor < (rec == 1 && f == 0 ? 0.5 : 0.05), juce::String (1 << f) + "x" + (rec ? " con recorte" : "") + ": 18 kHz con mezcla 0, 50 y 100 %", t + "dB");
    }
    q.pon ("Mezcla", "100");  q.pon01 ("Recorte del amplificador", 0);  q.pon01 ("Sobremuestreo", 2.0f / 3.0f);
    {
        q.prepara (48000, 512);
        const auto m = tono (q, 100, 1.0);
        trafo::Transformador<double> t;  t.prepara (trafo::Grupos::desde ({}), 192000);
        const int N = 1 << 17;  int k0 = int (std::lround (100.0 * 32768 / 48000));  if (k0 % 2 == 0) ++k0;
        std::vector<double> y (static_cast<size_t> (N));
        for (int i = -N; i < N; ++i) { const double s = t.procesa (5 * std::sin (2 * trafo::kPi * double (k0) * ((i + N) % N) / N));  if (i >= 0) y[size_t (i)] = s; }
        const auto r = espectro::mide (y, k0, 192000);
        revisa (std::fabs (m.thd / r.thd - 1) < 0.01, "distorsion a 100 Hz y 0 dBFS igual a la del nucleo solo", juce::String (100 * m.thd, 2) + " % y " + juce::String (100 * r.thd, 2) + " %");
        revisa (espectro::dB (m.alias) < -90, "aliasing con 4x", juce::String (espectro::dB (m.alias), 1) + " dB");
    }
    {
        q.pon ("Entrada", "20");  q.pon01 ("Recorte del amplificador", 1);
        q.prepara (48000, 512);
        const auto m = tono (q, 1000, 0.9);
        revisa (m.thd6 > 0.36 && m.thd6 < 0.395, "con el recorte a fondo se acerca a la onda cuadrada (38.9 %)", juce::String (100 * m.thd6, 2) + " %, aliasing " + juce::String (espectro::dB (m.alias), 1) + " dB");
        q.pon ("Entrada", "0");  q.pon01 ("Recorte del amplificador", 0);
    }

    std::printf ("\n5. Guardar y recuperar el estado\n");
    {
        juce::Random r (9);
        for (auto* a : q.p->getParameters()) if (! a->getName (64).containsIgnoreCase ("bypass")) a->setValueNotifyingHost (r.nextFloat());
        q.prepara (48000, 512);  q.corre (ruido (4096, 0.3), 512);  bombea (50);
        juce::MemoryBlock d;  q.p->getStateInformation (d);
        auto w = nuevo();  w.p->setStateInformation (d.getData(), int (d.getSize()));  bombea (50);
        double peor = 0;
        for (int i = 0; i < q.p->getParameters().size(); ++i)
        {
            auto *a = q.p->getParameters()[i], *b = w.p->getParameters()[i];
            // un interruptor o una lista solo tienen posiciones fijas: se compara lo que muestran
            const bool fijo = a->getNumSteps() < 100;
            const double e = fijo ? (a->getCurrentValueAsText() == b->getCurrentValueAsText() ? 0.0 : 1.0) : std::fabs (a->getValue() - b->getValue());
            peor = std::max (peor, e);
        }
        revisa (peor < 1e-5, "los controles vuelven a su sitio", "diferencia " + juce::String (peor, 7));
        q.prepara (48000, 512);  w.prepara (48000, 512);
        const auto x = ruido (24000, 0.5);
        const double e = dif (q.corre (x, 512), w.corre (x, 512));
        revisa (e < 1e-6, "y suena igual", "diferencia " + juce::String (e, 9));
        const char basura[] = "esto no es un estado";
        w.p->setStateInformation (basura, int (sizeof basura));  bombea (10);
        revisa (finito (w.corre (x, 512)), "un estado danado no lo rompe", "");
    }

    std::printf ("\n6. Maltrato\n");
    {
        auto w = nuevo();  w.prepara (48000, 512);  juce::Random r (4);
        Buf b (2, 512);  juce::MidiBuffer m;  bool fin = true;  double pico = 0;
        for (int k = 0; k < 1500; ++k)
        {
            if (k % 3 == 0) { auto* a = w.p->getParameters()[r.nextInt (w.p->getParameters().size())];  if (! a->getName (64).containsIgnoreCase ("bypass")) a->setValueNotifyingHost (r.nextFloat()); }
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) b.setSample (c, i, k % 100 == 50 && i == 7 ? std::numeric_limits<float>::quiet_NaN() : (k % 100 == 70 && i == 9 ? std::numeric_limits<float>::infinity() : 2.0f * r.nextFloat() - 1.0f));
            w.p->processBlock (b, m);
            for (int c = 0; c < 2; ++c) for (int i = 0; i < 512; ++i) { fin = fin && std::isfinite (b.getSample (c, i));  pico = std::max (pico, double (std::fabs (b.getSample (c, i)))); }
        }
        revisa (fin, "16 s moviendo controles al azar, con NaN e infinitos en la entrada", "pico " + juce::String (pico, 2));
        for (int k = 0; k < 20; ++k) { w.prepara (k % 2 ? 44100 : 96000, 16 << (k % 8));  w.corre (ruido (3000, 0.5), 16 << (k % 8)); }
        revisa (true, "20 reinicios seguidos", "");
    }
    {
        auto w = nuevo();  w.prepara (48000, 64);  Buf b (2, 64);  juce::MidiBuffer m;  double ant = 0, salto = 0;
        for (int k = 0; k < 4000; ++k)
        {
            if (k % 251 == 125) w.pon01 ("Bypass", (k / 251) % 2 == 0 ? 1.0f : 0.0f);
            for (int i = 0; i < 64; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, float (0.25 * std::sin (2 * trafo::kPi * 440 * (k * 64 + i) / 48000.0)));
            w.p->processBlock (b, m);
            for (int i = 0; i < 64; ++i) { const double v = b.getSample (0, i);  if (k > 20) salto = std::max (salto, std::fabs (v - ant));  ant = v; }
        }
        salto /= 0.25 * 2 * trafo::kPi * 440 / 48000;
        revisa (salto < 1.2, "activar y desactivar (Bypass) no produce clics", "salto mayor " + juce::String (salto, 2) + " veces el normal");
    }
    {
        auto w = nuevo();
        juce::AudioProcessor::BusesLayout l;  l.inputBuses.add (juce::AudioChannelSet::mono());  l.outputBuses.add (juce::AudioChannelSet::mono());
        const bool acepta = w.p->setBusesLayout (l);
        w.prepara (48000, 512);
        auto e = nuevo();  e.prepara (48000, 512);
        const auto x = ruido (24000, 0.8);
        const double d = acepta ? dif (w.corre (x, 512, 1), e.corre (x, 512)) : 1.0;
        revisa (acepta && d < 1e-6, "en mono suena igual que en estereo", "diferencia " + juce::String (d, 9));
    }

    std::printf ("\n7. Consumo (48 kHz, bloques de 512, estereo; %% de un nucleo del procesador)\n");
    for (int rec = 0; rec < 2; ++rec) for (int f = 0; f < 4; ++f)
    {
        auto w = nuevo();  w.pon01 ("Sobremuestreo", float (f) / 3.0f);  w.pon01 ("Recorte del amplificador", float (rec));
        w.prepara (48000, 512);
        const int bloques = 48000 / 512;  Buf b (2, 512), x (2, 512 * bloques);  juce::MidiBuffer m;
        const auto s = ruido (512 * bloques, 0.8);
        for (int c = 0; c < 2; ++c) for (int i = 0; i < x.getNumSamples(); ++i) x.setSample (c, i, float (s[size_t (i)]));
        double mejor = 1e9, peorBloque = 0;
        for (int rep = 0; rep < 5; ++rep)
        {
            double t = 0;
            for (int k = 0; k < bloques; ++k)
            {
                for (int c = 0; c < 2; ++c) b.copyFrom (c, 0, x, c, k * 512, 512);
                const auto a = std::chrono::steady_clock::now();
                w.p->processBlock (b, m);
                const double dt = std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count();
                t += dt;  if (rep > 0) peorBloque = std::max (peorBloque, dt);
            }
            mejor = std::min (mejor, t);
        }
        const double pct = 100.0 * mejor / (bloques * 512 / 48000.0);
        revisa (pct < 10.0, juce::String (1 << f) + "x" + (rec ? ", con recorte" : ""), juce::String (pct, 2) + " %   (peor bloque: " + juce::String (100.0 * peorBloque / (512 / 48000.0), 1) + " % del tiempo disponible)");
    }

    std::printf ("\n8. Ventana\n");
    {
        auto w = nuevo();  w.prepara (48000, 512);  bool ok = true;  juce::String tam;
        for (int k = 0; k < 3; ++k)
        {
            std::unique_ptr<juce::AudioProcessorEditor> ed (w.p->createEditorIfNeeded());
            ok = ok && ed != nullptr;
            if (ed != nullptr)
            {
                ed->setOpaque (true);  ed->addToDesktop (juce::ComponentPeer::windowIsTemporary);  ed->setTopLeftPosition (-3000, -3000);  ed->setVisible (true);
                for (int i = 0; i < 6; ++i) { w.corre (ruido (2048, 0.5, i + 1), 512);  bombea (40); }
                tam = juce::String (ed->getWidth()) + " x " + juce::String (ed->getHeight());
            }
            ed.reset();  bombea (20);
        }
        revisa (ok, "abre y cierra tres veces mientras suena", tam);
    }
    q.p.reset();
    std::printf ("\n%s (%d fallas)\n", fallas ? "HAY FALLAS" : "TODO BIEN", fallas);
    return fallas ? 1 : 0;
}
