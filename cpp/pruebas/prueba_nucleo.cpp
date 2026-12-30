// prueba_nucleo.cpp - comprueba el nucleo de audio sin JUCE.
//   prueba_nucleo            corre todas las pruebas (unos segundos) y devuelve 0 si pasan
#include "Modelo16.h"
#include "Espectro.h"
#include "../nucleo/Cadena.h"
#include <chrono>
#include <cstdio>
#include <functional>
#include <limits>
#include <random>

using namespace trafo;
using reloj = std::chrono::steady_clock;
static int fallas = 0;
static void revisa (bool ok, const char* texto, double valor, const char* unidad, double limite)
{
    std::printf ("  [%s] %-66s %10.3g %-3s (limite %g)\n", ok ? " OK  " : "FALLA", texto, valor, unidad, limite);
    if (! ok) ++fallas;
}
static double segundos (reloj::time_point a) { return std::chrono::duration<double> (reloj::now() - a).count(); }

static std::vector<double> ruidoRosa (int n, unsigned semilla)
{
    std::mt19937 r (semilla);  std::uniform_real_distribution<> U (-1.0, 1.0);
    std::vector<double> y (static_cast<size_t> (n));  double b0 = 0, b1 = 0, b2 = 0;
    for (auto& v : y)
    {
        const double w = U (r);
        b0 = 0.99765 * b0 + w * 0.0990460;  b1 = 0.963 * b1 + w * 0.2965164;  b2 = 0.57 * b2 + w * 1.0526913;
        v = (b0 + b1 + b2 + w * 0.1848) * 0.12;
    }
    return y;
}

/** Comprueba dm contra la ecuacion original, con la Langevin exacta y sin usar nada del
    nucleo: el desbalance debe cambiar de signo alrededor de dm. (Si el campo salta mucho en una
    sola muestra puede haber tres soluciones; cualquiera de ellas es valida.) */
static bool esSolucion (const Grupos& g, double fs, double h0, double m0, double e, double dm)
{
    const double K = g.tau * fs, B = 1.0 / (K * g.eps + 0.5), sg = e >= h0 ? 1.0 : -1.0, E = std::fabs (e - h0);
    h0 *= sg;  m0 *= sg;  dm *= sg;
    const double hi = E / K;
    if (m0 + dm >= 1.0 - 1e-12) return true;                      // llego a |M| = Ms
    auto falta = [&] (double s)
    {
        const double x = (E - K * s) * B, m = m0 + 0.5 * s, q = h0 + 0.5 * x + g.alfa * m, q2 = q * q;
        const bool chico = std::fabs (q) < 3e-2;
        const double ct = chico ? 0 : 1.0 / std::tanh (q);
        const double L  = chico ? q * (1 / 3.0 - q2 * (1 / 45.0 - q2 * 2 / 945.0)) : ct - 1.0 / q;
        const double dL = chico ? 1 / 3.0 - q2 * (1 / 15.0 - q2 * 2 / 189.0) : 1.0 - ct * ct + 1.0 / q2;
        const double r = std::max (L - m, 0.0), D = (1 - g.c) * g.kappa - g.alfa * r;
        return D <= 0 || s < ((1 - g.c) * r / D + g.c * dL) / (1 - g.c * g.alfa * dL) * x;
    };
    for (double tol : { 1e-3, 1e-4, 1e-5 })                       // fraccion del voltaje que empuja
    {
        const double w = 2 * (tol * E + 1e-9) / (K * B);          // 1e-9: ahi E es solo redondeo
        const bool abajo = dm - w <= 0 || falta (dm - w), arriba = dm + w >= hi || ! falta (dm + w);
        if (abajo && arriba) return true;
    }
    return false;
}

/** Corre un tono con un numero exacto de periodos en la ventana de medida. */
template <class F>
static espectro::Medida tono (F&& proceso, double f, double fs, int log2N = 16, double pre = 0.4, double fmax = 20000)
{
    const int N = 1 << log2N;
    int k0 = int (std::lround (f * N / fs));  if (k0 % 2 == 0) ++k0;
    const int nPre = int (std::ceil (pre * fs / N)) * N;
    std::vector<double> y (static_cast<size_t> (N));
    for (int i = -nPre; i < N; ++i)
    {
        const double s = proceso (std::sin (2.0 * kPi * double (k0) * i / N));
        if (i >= 0) y[size_t (i)] = s;
    }
    return espectro::mide (y, k0, fs, fmax);
}

int main()
{
    const Fisicos T;                                      // Tabla III
    const Grupos  G = Grupos::desde (T);
    const auto rosa = ruidoRosa (400000, 7);

    std::printf ("\n1. Funcion de Langevin aproximada\n");
    {
        double e0 = 0, e1 = 0;
        for (double x = -60; x <= 60; x += 7e-4)
        {
            double L, d, d2;  langevin (x, L, d, d2);
            const double x2 = x * x, ct = std::fabs (x) < 3e-2 ? 0 : 1.0 / std::tanh (x);
            const double Lr = std::fabs (x) < 3e-2 ? x * (1 / 3.0 - x2 * (1 / 45.0 - x2 * 2 / 945.0)) : ct - 1.0 / x;
            const double dr = std::fabs (x) < 3e-2 ? 1 / 3.0 - x2 * (1 / 15.0 - x2 * 2 / 189.0) : 1.0 / x2 - ct * ct + 1.0;
            e0 = std::max (e0, std::fabs (L - Lr));  e1 = std::max (e1, std::fabs (d - dr));
        }
        revisa (e0 < 2e-7, "error maximo de L", e0, "", 2e-7);
        revisa (e1 < 4e-7, "error maximo de L'", e1, "", 4e-7);
    }

    std::printf ("\n2. Una incognita contra las 16 de la tesis, muestra por muestra\n");
    {
        struct Caso { const char* nombre; double fs; std::function<double (double)> f; };
        const Caso casos[] = {
            { "1 kHz, 5 V, 96 kHz (Fig. 52)", 96000, [] (double t) { return 5 * std::sin (2 * kPi * 1000 * t); } },
            { "50 Hz, 5 V, 48 kHz (satura al 99 %)", 48000, [] (double t) { return 5 * std::sin (2 * kPi * 50 * t); } },
            { "30 Hz, 20 V, 48 kHz (muy saturado)", 48000, [] (double t) { return 20 * std::sin (2 * kPi * 30 * t); } } };
        for (const auto& c : casos)
        {
            referencia::Modelo16 r (T, c.fs);  Transformador<double> x;  x.prepara (G, c.fs);
            double d = 0, mx = 0;
            for (int i = 0; i < int (0.1 * c.fs); ++i)
            {
                const double v = c.f (i / c.fs), a = r.procesa (v), b = x.procesa (v);
                d = std::max (d, std::fabs (a - b));  mx = std::max (mx, std::fabs (a));
            }
            revisa (d / mx < 1e-4, c.nombre, d / mx, "", 1e-4);
        }
    }

    std::printf ("\n3. Muestras mal resueltas con ruido rosa de 5 V (mismo estado de partida)\n");
    for (double fs : { 48000.0, 192000.0 })
    {
        referencia::Modelo16 r (T, fs);
        Transformador<double> exacto, x;  exacto.prepara (G, fs);  exacto.fijaTolerancia (1e-13);  x.prepara (G, fs);
        int malos16 = 0, malos1 = 0;  double peor16 = 0, peor1 = 0;
        const int N = 96000;
        for (int i = 0; i < N; ++i)
        {
            const double v = 5 * rosa[size_t (i)];
            exacto.fijaEstado (r.y[10] / T.a, r.y[11] / T.Ms);
            const double e16 = std::fabs (r.procesa (v) - exacto.procesa (v));
            exacto.fijaEstado (x.campo(), x.magnetizacion());
            const double e1 = std::fabs (exacto.procesa (v) - x.procesa (v));
            malos16 += e16 > 5e-5;  malos1 += e1 > 5e-5;                    // -80 dB de 0.5 V
            peor16 = std::max (peor16, e16);  peor1 = std::max (peor1, e1);
        }
        std::printf ("  fs = %6.0f Hz: metodo general %d de %d (peor error %.3f V de 0.5 V); una incognita %d (peor %.1e V)\n",
                     fs, malos16, N, peor16, malos1, peor1);
        revisa (malos1 == 0, "muestras mal resueltas con una incognita", malos1, "", 0);
    }

    std::printf ("\n4. Robustez con parametros y senales al azar (400 combinaciones)\n");
    {
        std::mt19937 rng (3);  std::uniform_real_distribution<> U (0.0, 1.0);
        double peorRes = 0, mMax = 0;  long long its = 0, n = 0, malas = 0;  int itMax = 0;  bool finito = true;
        for (int q = 0; q < 400; ++q)
        {
            Fisicos p;
            p.Ms = 1e4 * std::pow (100, U (rng));  p.a = 2 * std::pow (100, U (rng));  p.k = std::pow (200, U (rng));
            p.c = 0.95 * U (rng);  p.alpha = 2.5 * U (rng) * p.a / p.Ms;  p.R1 = std::pow (600, U (rng));  p.R2 = std::pow (1e4, U (rng));
            p.A = 1e-5 * std::pow (40, U (rng));  p.n2 = p.n1 * std::pow (10, 2 * U (rng) - 1);
            const double fs = U (rng) < 0.5 ? 44100 : 192000, V = 0.01 * std::pow (1e4, U (rng));
            const Grupos g = Grupos::desde (p);  Transformador<double> x;  x.prepara (g, fs);
            const double K = g.tau * fs;
            const int ini = int (U (rng) * 300000);
            for (int i = 0; i < 8000; ++i)
            {
                double v = V * rosa[size_t (ini + i)];
                if (q % 10 == 0) v = (i / 50) % 2 ? V : -V;                // saltos bruscos
                const double h0 = x.campo(), m0 = x.magnetizacion(), y = x.procesa (v);
                const double dh = x.campo() - h0, dm = x.magnetizacion() - m0, e = g.gEnt * v;
                // la ecuacion del circuito debe cumplirse exactamente
                const double res = std::fabs (K * (dm + g.eps * dh) - (e - h0 - 0.5 * dh)) / (std::fabs (e) + std::fabs (h0) + 1e-9);
                peorRes = std::max (peorRes, res);  mMax = std::max (mMax, std::fabs (x.magnetizacion()));
                malas += ! esSolucion (g, fs, h0, m0, e, dm);
                its += x.ultimasIteraciones;  itMax = std::max (itMax, x.ultimasIteraciones);  ++n;
                finito = finito && std::isfinite (y);
            }
        }
        revisa (finito, "todas las salidas son numeros finitos", finito, "", 1);
        revisa (peorRes < 1e-9, "peor residuo relativo de la ecuacion del circuito", peorRes, "", 1e-9);
        revisa (mMax <= 1.0 + 1e-12, "la magnetizacion nunca pasa de Ms", mMax, "", 1);
        revisa (malas == 0, "muestras que no son solucion de la ecuacion original", double (malas), "", 0);
        revisa (itMax < Transformador<double>::maxIteraciones, "iteraciones en el peor caso", itMax, "", Transformador<double>::maxIteraciones);
        std::printf ("         %lld muestras, %.2f iteraciones en promedio\n", n, double (its) / double (n));
    }

    std::printf ("\n5. Senal pequena: debe ser un pasa-altos lineal de primer orden\n");
    for (double f : { 5.0, 9.0, 30.0, 1000.0 })
    {
        Transformador<double> x;  x.prepara (G, 48000);
        const auto m = tono ([&] (double s) { return x.procesa (1e-4 * s); }, f, 48000, 17, 1.0);
        const double f0 = std::lround (f * 131072 / 48000.0) % 2 ? std::lround (f * 131072 / 48000.0) * 48000.0 / 131072
                                                                 : (std::lround (f * 131072 / 48000.0) + 1) * 48000.0 / 131072;
        const double w = 2 * kPi * f0 * G.tauLineal(), teo = 1e-4 * G.ganancia() * w / std::sqrt (1 + w * w);
        char t[96];  std::snprintf (t, sizeof t, "%.1f Hz: diferencia con la formula", f0);
        revisa (std::fabs (espectro::dB (m.fund / teo)) < 0.05, t, espectro::dB (m.fund / teo), "dB", 0.05);
    }
    std::printf ("         corte de graves con la Tabla III: %.1f Hz\n", G.corteGraves());

    std::printf ("\n6. La distorsion del nucleo cae con la frecuencia (Tabla III, 5 V, 4x)\n   ");
    {
        double antes = 1e9;  bool cae = true;
        for (double f : { 50.0, 100.0, 139.3, 538.5, 1038.6, 5038.0, 10037.0 })
        {
            Transformador<double> x;  x.prepara (G, 192000);
            const auto m = tono ([&] (double s) { return x.procesa (5 * s); }, f, 192000, 17, 0.4, 70000);
            std::printf (" %.0f Hz: %.3g %% ", f, 100 * m.thd6);
            if (f >= 100.0) { cae = cae && m.thd6 < antes;  antes = m.thd6; }
        }
        std::printf ("\n");
        revisa (cae, "la distorsion baja siempre al subir la frecuencia", cae, "", 1);
    }

    std::printf ("\n7. Dos canales a la vez = dos canales por separado (bit a bit)\n");
    {
        std::mt19937 rng (11);  std::uniform_real_distribution<> U (0.0, 1.0);
        int distintos = 0, itPar = 0, itMono = 0;
        for (int q = 0; q < 40; ++q)
        {
            Fisicos p;
            if (q > 0) { p.Ms *= std::pow (10, U (rng) - 0.5);  p.a *= std::pow (10, U (rng) - 0.3);  p.k *= std::pow (10, U (rng) - 0.5);  p.c = 0.95 * U (rng); }
            const Grupos g = Grupos::desde (Cadena::limita (p));
            Transformador<double> a, b;  Transformador<Par> d;
            a.prepara (g, 96000);  b.prepara (g, 96000);  d.prepara (g, 96000);
            if (q % 2) { a.fijaTolerancia (1e-12);  b.fijaTolerancia (1e-12);  d.fijaTolerancia (1e-12); }
            for (int i = 0; i < 6000; ++i)
            {
                double s[2];
                const double vi = 5 * rosa[size_t (i + 100 * q)], vd = 2 * rosa[size_t (i + 60000)];
                Carriles<Par>::guarda (d.procesa (Par (vi, vd)), s);
                const double ya = a.procesa (vi), yb = b.procesa (vd);
                distintos += (s[0] != ya) + (s[1] != yb);
                itPar += d.ultimasIteraciones;  itMono += std::max (a.ultimasIteraciones, b.ultimasIteraciones);
            }
        }
        revisa (distintos == 0, "muestras distintas en 40 juegos de parametros", distintos, "", 0);
        revisa (itPar == itMono, "iteraciones de mas o de menos", itPar - itMono, "", 0);
    }

    std::printf ("\n8. Cadena completa\n");
    {
        auto corre = [] (const Ajustes& aj, double f, double amp, double fs, int lg = 17)
        {
            Cadena c;  c.prepara (fs);  c.ajusta (aj);  double b[2];
            return tono ([&] (double s) { b[0] = b[1] = amp * s;  c.procesa (b, 1);  return b[0]; }, f, fs, lg, 0.4);
        };
        Ajustes a;
        auto m = corre (a, 1000, 0.01, 192000);
        revisa (std::fabs (espectro::dB (m.fund / 0.01)) < 0.05, "ganancia a -40 dBFS y 1 kHz", espectro::dB (m.fund / 0.01), "dB", 0.05);
        a.entrada = 8.0;
        m = corre (a, 1000, 0.001, 192000);
        revisa (std::fabs (espectro::dB (m.fund / 0.001)) < 0.05, "igual con +18 dB de entrada y compensacion", espectro::dB (m.fund / 0.001), "dB", 0.05);
        a.entrada = 1.0;
        m = corre (a, 60, 0.5, 192000);
        const double parSin = m.par;
        a.polarizacion = 1.0;
        m = corre (a, 60, 0.5, 192000);
        revisa (m.par > 1e-3 && parSin < 1e-5, "la polarizacion crea armonicos pares (respecto a la fundamental)", m.par, "", 1e-3);
        std::printf ("         pares sin polarizacion: %.1e ; con polarizacion: %.1e\n", parSin, m.par);
        {
            Cadena c;  c.prepara (192000);  Ajustes q;  q.polarizacion = 2.0;  c.ajusta (q);
            double b[2], golpe = 0;
            for (int i = 0; i < 40000; ++i) { b[0] = b[1] = 0;  c.procesa (b, 1);  golpe = std::max (golpe, std::fabs (b[0])); }
            revisa (golpe < 1e-9, "arrancar con polarizacion y sin senal no produce golpe", golpe, "", 1e-9);
        }
        a.polarizacion = 0;  a.recorte = true;  a.umbral = 5;
        for (double mz : { 1.0, 0.5 })
        {
            a.mezcla = mz;  m = corre (a, 20000, 0.01, 192000);
            revisa (std::fabs (espectro::dB (m.fund / 0.01)) < 0.02, mz < 1 ? "20 kHz a 4x con recorte, mezcla 50 %" : "20 kHz a 4x con recorte", espectro::dB (m.fund / 0.01), "dB", 0.02);
        }
        a.mezcla = 1.0;  a.entrada = 10;
        for (double fs : { 48000.0, 96000.0, 192000.0, 384000.0 })
        {
            m = corre (a, 1000, 0.9, fs, 17);
            std::printf ("         recorte con +20 dB a 1 kHz, fs %3.0f kHz: THD(2-6) %.2f %%, alias %.1f dB\n", fs / 1000, 100 * m.thd6, espectro::dB (m.alias));
        }
        revisa (espectro::dB (m.alias) < -80, "alias del recorte a 8x", espectro::dB (m.alias), "dB", -80);

        // entradas invalidas y parametros imposibles
        Cadena c;  c.prepara (192000);  Ajustes malo;  malo.fis.Ms = std::numeric_limits<double>::quiet_NaN();  malo.fis.c = 99.7;
        malo.fis.alpha = 1e4;  malo.fis.a = -3;  c.ajusta (malo);
        bool fin = true;  double b[2];
        for (int i = 0; i < 20000; ++i)
        {
            b[0] = i % 97 == 0 ? std::numeric_limits<double>::quiet_NaN() : 1e6 * std::sin (0.1 * i);
            b[1] = i % 89 == 0 ? std::numeric_limits<double>::infinity() : std::sin (0.01 * i);
            c.procesa (b, 1);  fin = fin && std::isfinite (b[0]) && std::isfinite (b[1]);
        }
        revisa (fin, "NaN, infinito y parametros imposibles no rompen la salida", fin, "", 1);

        // cambio brusco de parametros con un tono: no debe haber saltos entre muestras
        Cadena d;  d.prepara (192000);  Ajustes x1, x2;  x2.fis.Ms = 6e4;  x2.fis.a = 60;  x2.fis.k = 80;  x2.fis.c = 0.1;  x2.fis.A = 1.5e-4;
        x2.entrada = 2;  x2.recorte = true;  x2.polarizacion = 0.5;  d.ajusta (x1);
        double ant = 0, salto = 0;
        for (int i = 0; i < 384000; ++i)
        {
            if (i % 38400 == 19200) d.ajusta (i % 76800 == 19200 ? x2 : x1);
            b[0] = b[1] = 0.25 * std::sin (2 * kPi * 440 * i / 192000.0);  d.procesa (b, 1);
            if (i > 2000) salto = std::max (salto, std::fabs (b[0] - ant));
            ant = b[0];
        }
        const double normal = 0.25 * 2 * kPi * 440 / 192000;
        revisa (salto / normal < 4, "salto maximo al cambiar todo de golpe / paso normal del tono", salto / normal, "x", 4);

        // silencio
        Cadena s;  s.prepara (192000);  s.ajusta (Ajustes {});
        for (int i = 0; i < 20000; ++i) { b[0] = b[1] = std::sin (0.002 * i);  s.procesa (b, 1); }
        for (int i = 0; i < 384000; ++i) { b[0] = b[1] = 0;  s.procesa (b, 1); }
        revisa (std::fabs (b[0]) < 1e-9, "salida 2 s despues de cortar la senal", std::fabs (b[0]), "", 1e-9);
    }

    std::printf ("\n9. Tiempos (mismo compilador, un solo hilo)\n");
    {
        const int N = 1 << 17;
        std::vector<double> in (size_t (2 * N)), out (size_t (2 * N));
        for (int i = 0; i < N; ++i) { in[size_t (2 * i)] = 5 * rosa[size_t (i)];  in[size_t (2 * i + 1)] = 5 * rosa[size_t (i + 90000)]; }
        double t1 = 1e9, t2 = 1e9, tc = 1e9, suma = 0;
        for (int r = 0; r < 15; ++r)
        {
            Transformador<double> x;  x.prepara (G, 192000);  auto a = reloj::now();
            for (int i = 0; i < N; ++i) out[size_t (i)] = x.procesa (in[size_t (2 * i)]);
            t1 = std::min (t1, segundos (a) / N);  suma += out[5];
            Transformador<Par> y;  y.prepara (G, 192000);  a = reloj::now();
            for (int i = 0; i < N; ++i) Carriles<Par>::guarda (y.procesa (Carriles<Par>::carga (&in[size_t (2 * i)])), &out[size_t (2 * i)]);
            t2 = std::min (t2, segundos (a) / N);  suma += out[5];
            Cadena c;  c.prepara (192000);  Ajustes aj;  aj.recorte = true;  c.ajusta (aj);
            out = in;  for (auto& v : out) v *= 0.2;
            a = reloj::now();  c.procesa (out.data(), N);  tc = std::min (tc, segundos (a) / N);  suma += out[5];
        }
        referencia::Modelo16 m (T, 192000);  const int M = 30000;  auto a = reloj::now();
        for (int i = 0; i < M; ++i) suma += m.procesa (in[size_t (2 * i)]);
        const double t16 = segundos (a) / M;
        std::printf ("  16 incognitas (tesis, en C++)     : %7.0f ns por muestra y canal -> %5.1f %% de un nucleo en estereo a 192 kHz\n", t16 * 1e9, 2 * t16 * 192000 * 100);
        std::printf ("  1 incognita, un canal             : %7.1f ns por muestra\n", t1 * 1e9);
        std::printf ("  1 incognita, dos canales a la vez : %7.1f ns por muestra (los dos) -> %5.2f %% de un nucleo en estereo a 192 kHz\n", t2 * 1e9, t2 * 192000 * 100);
        std::printf ("  cadena completa con recorte       : %7.1f ns por muestra (los dos) -> %5.2f %%\n", tc * 1e9, tc * 192000 * 100);
        std::printf ("  aceleracion en estereo            : x%.0f   (%g)\n", 2 * t16 / t2, suma * 0);
        revisa (t2 * 192000 < 0.10, "fraccion de un nucleo en estereo a 192 kHz", t2 * 192000, "", 0.10);
    }
    std::printf ("\n%s (%d fallas)\n", fallas ? "HAY FALLAS" : "TODO BIEN", fallas);
    return fallas ? 1 : 0;
}
