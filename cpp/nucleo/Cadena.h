// Cadena.h - cadena completa de audio, dos canales a la vez:
//
//   entrada -> ganancia (V) -> [recorte del amplificador, opcional] -> transformador -> mezcla -> salida
//
// La etapa de recorte viene apagada: asi la cadena es el modelo de la tesis (corregido).
// Existe porque los armonicos medidos en la tesis (Figs. 28-32) son los de una onda
// cuadrada, y eso lo produce el recorte del amplificador, no la saturacion del nucleo.
//
// Sin memoria dinamica ni bloqueos. Todos los cambios de parametros van suavizados.
#pragma once
#include "NucleoTransformador.h"

namespace trafo
{
/** Recorte simetrico con codo suave, con antialias por antiderivada (ADAA de orden 1). */
class Recorte
{
public:
    static constexpr double codo = 0.10;      // semiancho del codo, relativo al umbral

    void reinicia() noexcept { x1 = Par (0.0); F1 = Par (0.0); z1 = Par (0.0); }

    TRAFO_INLINE static Par f (Par x) noexcept
    {
        const Par ax = absoluto (x);
        const Par t  = maximo (ax - Par (1.0 - codo), Par (0.0));
        const Par y  = elige (ax < Par (1.0 + codo), ax - t * t * Par (0.25 / codo), Par (1.0));
        return conSignoDe (y, x);
    }
    TRAFO_INLINE static Par antiderivada (Par x) noexcept
    {
        const Par ax = absoluto (x);
        const Par t  = maximo (ax - Par (1.0 - codo), Par (0.0));
        const Par dentro = Par (0.5) * x * x - t * t * t * Par (1.0 / (12.0 * codo));
        constexpr double Fc = 0.5 * (1.0 + codo) * (1.0 + codo) - 2.0 * codo * codo / 3.0;
        return elige (ax < Par (1.0 + codo), dentro, Par (Fc) + (ax - Par (1.0 + codo)));
    }

    /** x normalizada al umbral. La antiderivada promedia dos muestras seguidas: apaga los agudos y
        retrasa media muestra. El filtro de un polo lo deshace (a 4x, menos de 0,01 dB a 20 kHz). */
    TRAFO_INLINE Par procesa (Par x) noexcept
    {
        const Par F  = antiderivada (x);
        const Par dx = x - x1;
        const auto junto = absoluto (dx) < Par (1.0e-5);
        const Par y  = elige (junto, f (Par (0.5) * (x + x1)), (F - F1) / elige (junto, Par (1.0), dx));
        x1 = x;  F1 = F;
        z1 = y * Par (1.0 + polo) - z1 * Par (polo);
        return z1;
    }

private:
    static constexpr double polo = 0.8;
    Par x1 { 0.0 }, F1 { 0.0 }, z1 { 0.0 };
};

struct Ajustes
{
    Fisicos fis;
    double voltiosEscala = 5.0;     // voltaje pico que corresponde a 0 dBFS (5 V: el de la tesis)
    double entrada       = 1.0;     // ganancia lineal
    double salida        = 1.0;     // ganancia lineal
    bool   compensar     = true;    // la salida baja lo mismo que sube la entrada
    bool   recorte       = false;
    double umbral        = 5.0;     // V pico a los que recorta el amplificador
    double polarizacion  = 0.0;     // campo continuo H/a (>= 0): crea armonicos pares
    double mezcla        = 1.0;     // 0: solo la senal limpia; 1: solo la procesada
};

class Cadena
{
public:
    static constexpr int bloqueControl = 32;

    /** fs: frecuencia a la que corre el modelo (ya sobremuestreada). */
    void prepara (double fs) noexcept
    {
        frec = fs;
        const double porBloque = bloqueControl / fs;
        suave = 1.0 - std::exp (-porBloque / 0.010);        // 10 ms
        inicializada = false;
        resta = 0;
        reinicia();
    }
    void reinicia() noexcept          { nucleo.reinicia(); rec.reinicia(); }
    void ajusta (const Ajustes& a) noexcept { meta = a; }

    /** x: nx2 muestras intercaladas (I, D, I, D...). Trabaja en el sitio. */
    void procesa (double* x, int n) noexcept
    {
        for (int i = 0; i < n;)
        {
            if (resta == 0) { control(); resta = bloqueControl; }
            const int m = std::min (resta, n - i);
            // el recorte entra y sale mezclado con la senal limpia: sin clic al activarlo
            if (mezRec > 0.0 || dMezRec != 0.0)  tramo<true>  (x + 2 * i, m);
            else                                 tramo<false> (x + 2 * i, m);
            i += m;  resta -= m;
        }
    }

    Par  campoAm() const noexcept        { return nucleo.campo() * Par (act.fis.a); }
    Par  magnetizacion() const noexcept  { return nucleo.magnetizacion(); }
    const Grupos& grupos() const noexcept { return g; }

    /** Lleva parametros fuera de rango a valores donde la ecuacion tiene solucion unica. */
    static Fisicos limita (Fisicos p) noexcept
    {
        auto lim = [] (double v, double a, double b, double def)
        {
            return std::isfinite (v) ? std::min (std::max (v, a), b) : def;
        };
        const Fisicos t;
        p.Ms = lim (p.Ms, 1.0e3, 5.0e6, t.Ms);     p.a  = lim (p.a, 0.1, 1.0e5, t.a);
        p.k  = lim (p.k, 1.0e-2, 1.0e5, t.k);      p.c  = lim (p.c, 0.0, 0.995, t.c);
        p.D  = lim (p.D, 1.0e-3, 1.0, t.D);        p.A  = lim (p.A, 1.0e-7, 1.0e-1, t.A);
        p.n1 = lim (p.n1, 1.0, 1.0e5, t.n1);       p.n2 = lim (p.n2, 1.0, 1.0e5, t.n2);
        p.R1 = lim (p.R1, 1.0e-2, 1.0e6, t.R1);    p.R2 = lim (p.R2, 1.0e-2, 1.0e9, t.R2);
        p.alpha = lim (p.alpha, 0.0, 2.5 * p.a / p.Ms, 0.0);   // alfa = alpha*Ms/a < 3
        return p;
    }

private:
    static bool acerca (double& v, double meta, double c) noexcept
    {
        const double d = meta - v;
        if (std::fabs (d) <= 1.0e-6 * (std::fabs (meta) + 1.0e-12)) { const bool cambio = d != 0.0; v = meta; return cambio; }
        v += c * d;
        return true;
    }

    void control() noexcept
    {
        Ajustes m = meta;
        m.fis = limita (m.fis);
        const double c = inicializada ? suave : 1.0;
        if (! inicializada) { act = m; act.entrada = act.salida = 0.0; gV = gOut = gS = 0.0; mezRec = m.recorte ? 1.0 : 0.0; }

        bool cambio = ! inicializada;
        const double aAntes = act.fis.a;
        double* v[] = { &act.fis.Ms, &act.fis.a, &act.fis.alpha, &act.fis.k, &act.fis.c, &act.fis.D,
                        &act.fis.A, &act.fis.n1, &act.fis.n2, &act.fis.R1, &act.fis.R2 };
        const double w[] = { m.fis.Ms, m.fis.a, m.fis.alpha, m.fis.k, m.fis.c, m.fis.D,
                             m.fis.A, m.fis.n1, m.fis.n2, m.fis.R1, m.fis.R2 };
        for (int i = 0; i < 11; ++i) cambio |= acerca (*v[i], w[i], c);
        if (cambio)
        {
            g = Grupos::desde (limita (act.fis));
            nucleo.prepara (g, frec);
            if (! inicializada)                             // con el campo continuo ya establecido: sin golpe al arrancar
                nucleo.fijaEstado (Par (m.polarizacion), Par (0.3 * m.polarizacion / (1.0 + 0.3 * m.polarizacion)));
            else if (act.fis.a != aAntes)                   // H (en A/m) no puede saltar
                nucleo.fijaEstado (nucleo.campo() * Par (aAntes / act.fis.a), nucleo.magnetizacion());
        }
        acerca (act.umbral, std::max (m.umbral, 1.0e-3), c);
        acerca (act.polarizacion, m.polarizacion, c);
        acerca (act.entrada, m.entrada, c);
        acerca (act.salida, m.salida, c);
        acerca (act.mezcla, m.mezcla, c);
        double mz = mezRec;
        acerca (mz, m.recorte ? 1.0 : 0.0, c);
        if (mz < 1.0e-5 && ! m.recorte) mz = 0.0;

        // rampas lineales dentro del bloque de control
        const double V = m.voltiosEscala;
        const double gvFin  = act.entrada * V;
        const double gComp  = m.compensar ? std::max (act.entrada, 1.0e-4) : 1.0;
        compSuave = inicializada ? compSuave + c * (1.0 / gComp - compSuave) : 1.0 / gComp;
        const double goFin  = act.mezcla * act.salida * compSuave / (V * g.ganancia());
        dgV     = (gvFin - gV) / bloqueControl;
        dgOut   = (goFin - gOut) / bloqueControl;
        dgS     = (1.0 - act.mezcla - gS) / bloqueControl;
        dMezRec = (mz - mezRec) / bloqueControl;
        inicializada = true;
    }

    template <bool conRecorte>
    void tramo (double* x, int n) noexcept
    {
        const Par U (act.umbral), iU (1.0 / act.umbral), pol (act.polarizacion);
        for (int i = 0; i < n; ++i)
        {
            Par v = Carriles<Par>::carga (x + 2 * i);
            v = elige (absoluto (v) < Par (1.0e3), v, Par (0.0));   // descarta NaN, Inf y basura
            const Par limpia = v;
            v = v * Par (gV);
            if constexpr (conRecorte)
            {
                const Par r = rec.procesa (v * iU) * U;
                v = v + Par (mezRec) * (r - v);
                mezRec += dMezRec;
            }
            Carriles<Par>::guarda (nucleo.procesa (v, pol) * Par (gOut) + limpia * Par (gS), x + 2 * i);
            gV += dgV;  gOut += dgOut;  gS += dgS;
        }
    }

    Transformador<Par> nucleo;
    Recorte rec;
    Ajustes meta, act;
    Grupos g;
    double frec = 48000.0, suave = 1.0, compSuave = 1.0;
    double gV = 0, gOut = 0, gS = 0, dgV = 0, dgOut = 0, dgS = 0, mezRec = 0, dMezRec = 0;
    int resta = 0;
    bool inicializada = false;
};
} // namespace trafo
