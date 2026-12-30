// Parametros.h - lista de controles del plugin y sus ajustes de fabrica
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Texto.h"
#include "Cadena.h"
#include <array>
#include <vector>

namespace id
{
inline constexpr const char* entrada = "entrada";
inline constexpr const char* salida = "salida";
inline constexpr const char* mezcla = "mezcla";
inline constexpr const char* compensar = "compensar";
inline constexpr const char* ms = "ms";
inline constexpr const char* a = "a";
inline constexpr const char* k = "k";
inline constexpr const char* c = "c";
inline constexpr const char* alfa = "alfa";
inline constexpr const char* area = "area";
inline constexpr const char* r1 = "r1";
inline constexpr const char* r2 = "r2";
inline constexpr const char* asimetria = "asimetria";
inline constexpr const char* recorte = "recorte";
inline constexpr const char* umbral = "umbral";
inline constexpr const char* sobremuestreo = "sobremuestreo";
} // namespace id

namespace parametros
{
inline constexpr double voltiosCeroDb = 5.0;      // 0 dBFS = 5 V pico (la fuente de la Fig. 22)

inline juce::String numero (double v)
{
    const double x = std::abs (v);
    if (x >= 1.0e5) return fijo (v / 1000.0, 0) + "k";
    if (x >= 1.0e4) return fijo (v / 1000.0, 1) + "k";
    if (x >= 1000.0) return fijo (v / 1000.0, 2) + "k";
    if (x >= 100.0) return fijo (v, 0);
    if (x >= 10.0)  return fijo (v, 1);
    return fijo (v, 2);
}

inline double lee (const juce::String& t)
{
    const auto s = t.trim().toLowerCase().replaceCharacter (',', '.');
    return s.getDoubleValue() * (s.containsChar ('k') ? 1000.0 : 1.0);
}

inline juce::AudioProcessorValueTreeState::ParameterLayout crea()
{
    using F = juce::AudioParameterFloat;
    using R = juce::NormalisableRange<float>;
    juce::AudioProcessorValueTreeState::ParameterLayout p;

    auto lineal = [&] (const char* i, const char* nombre, float lo, float hi, float def, const char* unidad, int dec)
    {
        p.add (std::make_unique<F> (juce::ParameterID { i, 1 }, u8 (nombre), R (lo, hi), def,
               juce::AudioParameterFloatAttributes().withLabel (u8 (unidad))
                   .withStringFromValueFunction ([dec] (float v, int) { return fijo (v, dec); })
                   .withValueFromStringFunction ([] (const juce::String& t) { return float (lee (t)); })));
    };
    auto logaritmico = [&] (const char* i, const char* nombre, float lo, float hi, float def, const char* unidad)
    {
        const R r (lo, hi,
                   [] (float a, float b, float x) { return a * std::pow (b / a, x); },
                   [] (float a, float b, float v) { return std::log (v / a) / std::log (b / a); });
        p.add (std::make_unique<F> (juce::ParameterID { i, 1 }, u8 (nombre), r, def,
               juce::AudioParameterFloatAttributes().withLabel (u8 (unidad))
                   .withStringFromValueFunction ([] (float v, int) { return numero (v); })
                   .withValueFromStringFunction ([] (const juce::String& t) { return float (lee (t)); })));
    };
    auto interruptor = [&] (const char* i, const char* nombre, bool def)
    {
        p.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { i, 1 }, u8 (nombre), def));
    };

    lineal      (id::entrada,   "Entrada",               -24.0f,  36.0f,   0.0f,   "dB", 1);
    lineal      (id::salida,    "Salida",                -24.0f,  24.0f,   0.0f,   "dB", 1);
    lineal      (id::mezcla,    "Mezcla",                  0.0f, 100.0f, 100.0f,   "%",  0);
    interruptor (id::compensar, "Compensar nivel", true);
    logaritmico (id::ms,        "Saturación (Ms)",        2.0e4f, 2.0e6f, 2.75e5f, "A/m");
    logaritmico (id::a,         "Forma (a)",              2.0f,   200.0f, 14.1f,   "A/m");
    logaritmico (id::k,         "Pérdidas (k)",           1.0f,   200.0f, 17.8f,   "A/m");
    lineal      (id::c,         "Reversibilidad (c)",     0.0f,   0.95f,  0.55f,   "",   2);
    lineal      (id::alfa,      "Acople (alfa x 1e-5)",   0.0f,   20.0f,  5.0f,    "",   1);
    logaritmico (id::area,      "Sección del núcleo",     0.1f,   10.0f,  0.454f,  "cm²");
    logaritmico (id::r1,        "Resistencia de fuente",  1.0f,   600.0f, 10.0f,   "Ω");
    logaritmico (id::r2,        "Resistencia de carga",   1.0f, 10000.0f, 10.0f,   "Ω");
    lineal      (id::asimetria, "Asimetría",              0.0f, 100.0f,   0.0f,    "%",  0);
    interruptor (id::recorte,   "Recorte del amplificador", false);
    lineal      (id::umbral,    "Umbral de recorte",    -24.0f,  12.0f,   0.0f,    "dB", 1);
    p.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id::sobremuestreo, 1 }, "Sobremuestreo",
                                                         juce::StringArray { "1x", "2x", "4x", "8x" }, 2));
    return p;
}

/** Lee los controles y arma los ajustes de la cadena. Guarda los punteros: no busca por
    nombre ni reserva memoria, asi que sirve en el hilo de audio. */
class Lector
{
public:
    explicit Lector (const juce::AudioProcessorValueTreeState& s)
    {
        const char* ids[] = { id::entrada, id::salida, id::mezcla, id::compensar, id::ms, id::a, id::k, id::c, id::alfa,
                              id::area, id::r1, id::r2, id::asimetria, id::recorte, id::umbral, id::sobremuestreo };
        for (size_t i = 0; i < p.size(); ++i) p[i] = s.getRawParameterValue (ids[i]);
    }
    trafo::Ajustes ajustes() const noexcept
    {
        trafo::Ajustes j;
        j.voltiosEscala = voltiosCeroDb;
        j.entrada   = lineal (v (0));    j.salida = lineal (v (1));
        j.compensar = v (3) > 0.5;
        j.fis.Ms = v (4);   j.fis.a = v (5);   j.fis.k = v (6);   j.fis.c = v (7);
        j.fis.alpha = v (8) * 1.0e-5;
        j.fis.A  = v (9) * 1.0e-4;
        j.fis.R1 = v (10);  j.fis.R2 = v (11);
        j.polarizacion = 0.02 * v (12);           // 100 % = campo continuo de 2*a
        j.recorte = v (13) > 0.5;
        j.umbral  = voltiosCeroDb * lineal (v (14));
        j.mezcla  = 0.01 * v (2);
        return j;
    }
    int sobremuestreo() const noexcept  { return juce::jlimit (0, 3, juce::roundToInt (v (15))); }

private:
    static double lineal (double db) noexcept { return std::pow (10.0, db / 20.0); }
    double v (size_t i) const noexcept        { return double (p[i]->load (std::memory_order_relaxed)); }
    std::array<const std::atomic<float>*, 16> p {};
};

struct Preajuste
{
    const char* nombre;
    float entrada, ms, a, k, c, alfa, area, r1, r2, asimetria;
    bool recorte;
    float umbral;
};

inline const std::vector<Preajuste>& fabrica()
{
    //  nombre                                 ent   Ms      a      k      c     alfa  area    R1   R2     asim  rec    umbral
    static const std::vector<Preajuste> p {
        { "Tesis (Tabla III, corregida)",      0,    2.75e5f, 14.1f, 17.8f, 0.55f, 5.0f, 0.454f, 10,  10,    0,    false, 0 },
        { "Graves con cuerpo",                 0,    2.75e5f, 14.1f, 17.8f, 0.55f, 5.0f, 1.6f,   20,  600,   0,    false, 0 },
        { "Núcleo pequeño, saturado",          3,    2.75e5f, 20.0f, 30.0f, 0.30f, 5.0f, 0.30f,  8,   600,   0,    false, 0 },
        { "Asimétrico (armónicos pares)",      0,    2.75e5f, 14.1f, 17.8f, 0.55f, 5.0f, 1.0f,   20,  600,   35,   false, 0 },
        { "Parecido al API medido (recorte)",  24,   2.75e5f, 14.1f, 17.8f, 0.55f, 5.0f, 3.2f,   50,  600,   0,    true,  0 },
    };
    return p;
}
} // namespace parametros
