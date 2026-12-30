// NucleoTransformador.h - transformador de dos devanados con histeresis de Jiles-Atherton
//
// Es el mismo modelo de la tesis (Marin, 2024): ecuaciones (51)-(63), con el signo de la
// corriente de carga corregido, y la misma regla trapezoidal en estados canonicos (65).
// La diferencia es que aqui el sistema de 16 incognitas (69) esta despejado a mano y
// queda UNA incognita por muestra.
//
//     l = pi*D        G = n1^2/R1 + n2^2/R2
//     h = H/a         m = M/Ms        e = n1*vs/(R1*l*a)
//
//     tau*(dm/dt + eps*dh/dt) = e - h          v2 = gSal*(e - h)
//     dm/dt = J(h, m) * dh/dt                  (Jiles-Atherton)
//
// Con punto medio implicito, K = tau*fs y E = e[n] - h0, la incognita es s = dm y
//
//     x(s) = (E - K*s) / (K*eps + 1/2)  =  dh
//     F(s) = s - J(h0 + x/2, m0 + s/2) * x(s) = 0
//
// Por ser J >= 0, el signo de dh es el de E (se conoce antes de resolver) y la solucion
// esta siempre entre 0 y E/K. Se usa Newton dentro de ese intervalo: no puede divergir.
//
// Sin dependencias, sin memoria dinamica, sin bloqueos: apto para el hilo de audio.
#pragma once
#include "Vectores.h"

namespace trafo
{
constexpr double kMu0 = 1.2566370614e-6;
constexpr double kPi  = 3.14159265358979323846;

/** Parametros fisicos. Los valores por defecto son los de la Tabla III de la tesis. */
struct Fisicos
{
    double Ms    = 2.75e5;    // magnetizacion de saturacion (A/m)
    double a     = 14.1;      // forma de la curva anhisteretica (A/m)
    double alpha = 5.0e-5;    // acople entre dominios
    double k     = 17.8;      // perdidas / ancho del lazo (A/m)
    double c     = 0.55;      // reversibilidad, entre 0 y 1
    double D     = 2.4e-2;    // diametro medio del toroide (m)
    double A     = 4.54e-5;   // seccion del nucleo (m2)
    double n1    = 230.0;     // vueltas del primario
    double n2    = 23.0;      // vueltas del secundario
    double R1    = 10.0;      // resistencia de la fuente (ohm)
    double R2    = 10.0;      // carga (ohm)
};

/** Los 11 parametros fisicos se reducen a 5 grupos adimensionales y dos ganancias. */
struct Grupos
{
    double alfa = 0, kappa = 0, c = 0, eps = 0, tau = 0, gEnt = 0, gSal = 0;

    static Grupos desde (const Fisicos& p) noexcept
    {
        const double l = kPi * p.D;
        const double G = p.n1 * p.n1 / p.R1 + p.n2 * p.n2 / p.R2;
        Grupos g;
        g.alfa  = p.alpha * p.Ms / p.a;
        g.kappa = p.k / p.a;
        g.c     = p.c;
        g.eps   = p.a / p.Ms;
        g.tau   = kMu0 * p.A * G * p.Ms / (l * p.a);
        g.gEnt  = p.n1 / (p.R1 * l * p.a);
        g.gSal  = p.n2 * l * p.a / G;
        return g;
    }

    /** Ganancia de voltaje a media frecuencia (sin saturar). */
    double ganancia() const noexcept    { return gEnt * gSal; }

    /** Constante de tiempo a senal pequena: el transformador es un pasa-altos. */
    double tauLineal() const noexcept
    {
        const double J0 = (c / 3.0) / (1.0 - c * alfa / 3.0);
        return tau * (J0 + eps);
    }
    double corteGraves() const noexcept { return 1.0 / (2.0 * kPi * tauLineal()); }

    /** Limites en los que el modelo tiene sentido fisico y la ecuacion tiene solucion unica. */
    bool valido() const noexcept
    {
        return Fin (alfa) && Fin (kappa) && Fin (eps) && Fin (tau) && Fin (gEnt) && Fin (gSal)
            && c >= 0.0 && c < 1.0 && kappa > 0.0 && eps > 0.0 && tau > 0.0
            && alfa >= 0.0 && alfa < 3.0;     // alfa >= 3: la curva anhisteretica se dobla
    }

private:
    static bool Fin (double x) noexcept { return std::isfinite (x); }
};

/** L(x), L'(x) y L''(x) sin tangentes hiperbolicas y con una sola division.
    Fraccion continua hasta el nivel 23 para |x| < 8.28 y 1 - 1/|x| por encima.
    Error maximo: 1.3e-7 en L y 2.6e-7 en L' (-132 dB). */
template <class V>
TRAFO_INLINE void langevin (V x, V& L, V& dL, V& d2L) noexcept
{
    const V z = x * x, z2 = z * z, z4 = z2 * z2;
    const V P = (V (1.0) + z * V (9.0 / 115.0))
              + z2 * (V (4.0 / 2415.0) + z * V (1.0 / 82593.0))
              + z4 * (V (1.0 / 36038079.0) + z * V (1.0 / 105411381075.0));
    const V R = (V (3.0) + z * V (10.0 / 23.0))
              + z2 * (V (12.0 / 805.0) + z * V (8.0 / 45885.0))
              + z4 * (V (1.0 / 1404081.0) + z * V (2.0 / 2702855925.0));
    const V ax = absoluto (x);
    const auto chico = ax < V (8.28);
    const V q  = elige (chico, P, V (1.0)) / elige (chico, R, ax);   // L(x)/x   o   1/|x|

    const V Lc  = x * q;
    const V dLc = V (1.0) - Lc * Lc - V (2.0) * q;
    L   = elige (chico, Lc, conSignoDe (V (1.0) - q, x));
    dL  = elige (chico, dLc, q * q);
    // L'' solo se usa en la derivada de Newton: no necesita tanta precision
    const V t = (V (3.0) * q - V (1.0) + z * q * q) / (z + V (1.0e-9));
    d2L = elige (chico, V (2.0) * (x * t - Lc * dLc), conSignoDe (V (2.0) * q * q * q, -x));
}

/** El transformador. V = double (un canal) o Par (dos canales a la vez). */
template <class V>
class Transformador
{
public:
    static constexpr int maxIteraciones = 24;          // lo normal es 1 o 2

    void prepara (const Grupos& g, double fs) noexcept
    {
        alfa = g.alfa;  c = g.c;  nc = 1.0 - g.c;  ncK = nc * g.kappa;
        gEnt = g.gEnt;  gSal = g.gSal;
        K    = g.tau * fs;
        iK   = 1.0 / K;
        B    = 1.0 / (K * g.eps + 0.5);
        KB   = K * B;
        d0   = g.eps + 0.5 * iK;
        dQ   = 0.5 * (alfa - KB);
    }

    void reinicia() noexcept  { h = V (0.0); m = V (0.0); u = V (1.0); }

    /** Tolerancia del ultimo paso de Newton. Como el metodo es cuadratico, con 1e-4 el
        error real de la salida queda por debajo de -120 dB. */
    void fijaTolerancia (double t) noexcept  { tol = t; }

    /** vs en voltios -> voltaje en la carga, en voltios. polarizacion: campo continuo H/a. */
    TRAFO_INLINE V procesa (V vs, V polarizacion = V (0.0)) noexcept
    {
        const V e  = vs * V (gEnt) + polarizacion;
        const V E0 = e - h;
        const V sg = conSignoDe (V (1.0), E0);            // delta de Jiles-Atherton
        const V E  = absoluto (E0);
        const V h0 = h * sg, m0 = m * sg;                 // simetria impar: siempre "subiendo"

        V x;
        const V s = resuelve (h0, m0, E, x);
        h = h + sg * x;
        m = m + sg * s;
        return V (gSal) * (e - h + V (0.5) * sg * x);     // e - h en el punto medio
    }

    V campo() const noexcept          { return h; }       // H/a
    V magnetizacion() const noexcept  { return m; }       // M/Ms
    void fijaEstado (V hh, V mm) noexcept { h = hh; m = mm; }

    int ultimasIteraciones = 0;

private:
    TRAFO_INLINE V resuelve (V h0, V m0, V E, V& x) noexcept
    {
        V lo (0.0), hi = E * V (iK);
        V s = hi * u / (u + V (d0));                      // prediccion: la pendiente anterior
        const V tolS = (E * V (tol) + V (1.0e-10)) * V (1.0 / KB);
        V ant = V (4.0) * hi;                             // paso anterior
        auto listo = V (1.0) < V (0.0);                   // ningun canal ha terminado
        auto libre = V (0.0) < V (1.0);

        int it = 0;
        for (;;)
        {
            ++it;
            const V xx = (E - V (K) * s) * V (B);
            const V mm = m0 + V (0.5) * s;
            const V Q  = h0 + V (0.5) * xx + V (alfa) * mm;
            V L, dL, d2L;
            langevin (Q, L, dL, d2L);

            // J = [ nc*r/D + c*L' ] / (1 - c*alfa*L')   con D = nc*kappa - alfa*r
            // Se multiplica todo por D*(1 - c*alfa*L') para no dividir ni tocar la singularidad.
            const V r   = L - mm;
            const auto irr = r > V (0.0);                 // delta_M
            const V rp  = maximo (r, V (0.0));
            const V D   = V (ncK) - V (alfa) * rp;
            const V den = V (1.0) - V (c * alfa) * dL;
            const V Pp  = D * den;
            const V N   = V (nc) * rp + V (c) * dL * D;
            const V F   = s * Pp - N * xx;

            // derivada exacta respecto a s
            const V d2  = d2L * V (dQ);
            const V dr  = elige (irr, dL * V (dQ) - V (0.5), V (0.0));
            const V dD  = -(V (alfa) * dr);
            const V dP  = dD * den - D * V (c * alfa) * d2;
            const V dN  = V (nc) * dr + V (c) * (d2 * D + dL * dD);
            const V dF  = Pp + s * dP - dN * xx + N * V (KB);

            // D <= 0 es la singularidad de Jiles-Atherton (dM/dH infinito): el flujo sube
            // tan rapido como lo permita el voltaje, o sea, la solucion esta mas arriba.
            // Se pregunta aparte porque ahi, con c y alfa altos, el signo de F engana.
            const auto regular = D > V (0.0);
            const auto falta   = une (F < V (0.0), D <= V (0.0));
            lo = elige (falta, s, lo);
            hi = elige (falta, hi, s);
            libre = libre & falta;                        // nadie ha probado todavia el borde de arriba

            // Newton, salvo que se salga del intervalo, que pueda caer en la raiz falsa de
            // D < 0, o que el paso no se reduzca (salta de un lado a otro del quiebre r = 0)
            V sn = s - F / dF;
            const auto sirve = (lo <= sn) & (sn <= hi) & une (regular, N > V (0.0))
                             & une (libre, absoluto (sn - s) <= V (0.5) * ant);
            sn = elige (sirve, sn, elige (libre, hi, V (0.5) * (lo + hi)));
            sn = elige (listo, s, sn);                    // el canal que ya termino no se mueve
            const V paso = sn - s;
            ant = absoluto (paso);
            // No vale parar justo antes del quiebre: al otro lado la pendiente es otra
            const auto cerca = (ant <= tolS) & regular & (V (0.0) <= rp + dr * paso);
            listo = une (listo, une (cerca, hi <= lo));
            s = sn;
            if (todos (listo) || it >= maxIteraciones)
                break;
        }
        ultimasIteraciones = it;
        // |M| no puede pasar de Ms: lo que falte de flujo lo pone el campo (nucleo saturado)
        s = minimo (s, maximo (V (1.0) - m0, V (0.0)));
        x = (E - V (K) * s) * V (B);
        u = s / maximo (x, V (1.0e-30));
        u = minimo (maximo (u, V (1.0e-12)), V (1.0e6));
        return s;
    }

    V h { 0.0 }, m { 0.0 }, u { 1.0 };
    double alfa = 0, c = 0, nc = 0, ncK = 0, gEnt = 0, gSal = 0;
    double K = 1, iK = 1, B = 1, KB = 1, d0 = 0, dQ = 0, tol = 1.0e-4;
};
} // namespace trafo
