// identificar.cpp - busqueda de parametros con PSO, con cuatro cambios respecto a la tesis:
//
//   1. Se compara el VOLTAJE de salida del modelo, no dM/dt.
//   2. El error es en dB y armonico con armonico (el 3o con el 3o), no posicion con posicion
//      del espectro: asi no importa que el tono medido este en 1038 Hz y no en 1000 Hz.
//   3. Un solo juego de parametros para todas las frecuencias y niveles.
//   4. Se buscan los grupos adimensionales. Los 11 parametros fisicos no se pueden separar
//      a partir de la salida (por ejemplo, solo importa el producto Ms*A).
//
// Uso:
//   identificar sintetico              recupera parametros conocidos (Tabla III)
//   identificar medicion datos.csv     ajusta los armonicos medidos en la tesis
#include "../nucleo/Cadena.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <functional>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace trafo;
static double dB (double x) { return 20.0 * std::log10 (x + 1e-12); }

struct Tono { double f = 0, nivel = 1; std::vector<int> n; std::vector<double> dB; };   // dB respecto a la fundamental

/** Parametros de busqueda (fisicamente: g.gEnt*V, tau, alfa, kappa, c y el recorte). */
struct Juego { double e = 100, tau = 0.08, alfa = 1, kappa = 1, c = 0.5, exceso = 0; };

static std::vector<double> armonicos (const Juego& j, double f, double nivel, const std::vector<int>& orden, double fsBase)
{
    int M = int (std::lround (fsBase / f));  if (M % 2 == 0) ++M;      // muestras por periodo, impar
    const double fs = f * M;
    Grupos g;  g.alfa = j.alfa;  g.kappa = j.kappa;  g.c = j.c;  g.eps = 5e-5;  g.tau = j.tau;  g.gEnt = 1;  g.gSal = 1;
    Transformador<double> x;  x.prepara (g, fs);
    const int ciclos = 4;                                              // arranca en coseno: sin flujo continuo
    std::vector<double> y (static_cast<size_t> (M));
    for (int i = 0; i < ciclos * M; ++i)
    {
        double v = nivel * std::cos (2.0 * kPi * i / M);
        if (j.exceso > 0) { const double w = v * j.exceso;  v = w > 1 ? 1 : (w < -1 ? -1 : w); }
        const double s = x.procesa (j.e * v);
        if (i >= (ciclos - 1) * M) y[size_t (i - (ciclos - 1) * M)] = s;
    }
    auto amp = [&] (int n)
    {
        double a = 0, b = 0;
        for (int i = 0; i < M; ++i)
        {
            const double t = 2.0 * kPi * double ((long long) n * i % M) / M;
            a += y[size_t (i)] * std::cos (t);  b += y[size_t (i)] * std::sin (t);
        }
        return std::sqrt (a * a + b * b);
    };
    const double a1 = amp (1);
    std::vector<double> r;
    for (int n : orden) r.push_back (dB (amp (n) / (a1 + 1e-30)));
    return r;
}

static double costo (const Juego& j, const std::vector<Tono>& datos, double fsBase, double piso)
{
    double s = 0;  int n = 0;
    for (const auto& t : datos)
    {
        const auto r = armonicos (j, t.f, t.nivel, t.n, fsBase);
        double st = 0;
        for (size_t i = 0; i < r.size(); ++i)
        {
            const double d = std::max (r[i], piso) - std::max (t.dB[i], piso);
            st += d * d;
        }
        s += st / double (r.size());  ++n;                             // cada tono pesa lo mismo
    }
    return std::sqrt (s / n);
}

struct Rango { double a, b; bool log; };
struct Resultado { std::vector<double> x; double f = 1e30; long long evals = 0; double seg = 0; };

/** PSO clasico (inercia + mejor propio + mejor global) y un afinado final por Nelder-Mead. */
static Resultado pso (const std::vector<Rango>& R, const std::function<double (const std::vector<double>&)>& fun,
                      int particulas, int iteraciones, unsigned semilla)
{
    const auto t0 = std::chrono::steady_clock::now();
    const size_t D = R.size(), P = size_t (particulas);
    auto real = [&] (const std::vector<double>& z)
    {
        std::vector<double> x (D);
        for (size_t d = 0; d < D; ++d)
        {
            const double q = std::min (1.0, std::max (0.0, z[d]));
            x[d] = R[d].log ? R[d].a * std::pow (R[d].b / R[d].a, q) : R[d].a + (R[d].b - R[d].a) * q;
        }
        return x;
    };
    std::mt19937 rng (semilla);  std::uniform_real_distribution<> U (0, 1);
    std::vector<std::vector<double>> z (P, std::vector<double> (D)), v = z, mejor;
    std::vector<double> fz (P), fm (P, 1e30);
    for (size_t p = 0; p < P; ++p) for (size_t d = 0; d < D; ++d) { z[p][d] = U (rng);  v[p][d] = 0.2 * (U (rng) - 0.5); }
    mejor = z;
    std::vector<double> gb (D);  double fg = 1e30;  long long evals = 0;
    const unsigned hilos = std::max (1u, std::min (12u, std::thread::hardware_concurrency() > 4 ? std::thread::hardware_concurrency() - 4 : 1u));

    for (int it = 0; it < iteraciones; ++it)
    {
        std::atomic<size_t> sig { 0 };
        std::vector<std::thread> h;
        for (unsigned k = 0; k < hilos; ++k)
            h.emplace_back ([&] { for (size_t p; (p = sig++) < P;) fz[p] = fun (real (z[p])); });
        for (auto& t : h) t.join();
        evals += (long long) P;
        for (size_t p = 0; p < P; ++p)
        {
            if (fz[p] < fm[p]) { fm[p] = fz[p];  mejor[p] = z[p]; }
            if (fz[p] < fg)    { fg = fz[p];  gb = z[p]; }
        }
        const double w = 0.8 - 0.4 * it / iteraciones;
        for (size_t p = 0; p < P; ++p) for (size_t d = 0; d < D; ++d)
        {
            v[p][d] = w * v[p][d] + 1.5 * U (rng) * (mejor[p][d] - z[p][d]) + 1.5 * U (rng) * (gb[d] - z[p][d]);
            v[p][d] = std::min (0.25, std::max (-0.25, v[p][d]));
            z[p][d] += v[p][d];
            if (z[p][d] < 0) { z[p][d] = -z[p][d] * 0.5;  v[p][d] *= -0.5; }
            if (z[p][d] > 1) { z[p][d] = 1 - (z[p][d] - 1) * 0.5;  v[p][d] *= -0.5; }
        }
    }
    // Nelder-Mead desde el mejor punto
    std::vector<std::vector<double>> s (D + 1, gb);  std::vector<double> fs (D + 1, fg);
    for (size_t d = 0; d < D; ++d) { s[d + 1][d] += s[d + 1][d] < 0.5 ? 0.03 : -0.03;  fs[d + 1] = fun (real (s[d + 1]));  ++evals; }
    for (int it = 0; it < 60 * int (D); ++it)
    {
        size_t hi = 0, lo = 0;
        for (size_t i = 1; i <= D; ++i) { if (fs[i] > fs[hi]) hi = i;  if (fs[i] < fs[lo]) lo = i; }
        std::vector<double> c (D, 0.0);
        for (size_t i = 0; i <= D; ++i) if (i != hi) for (size_t d = 0; d < D; ++d) c[d] += s[i][d] / double (D);
        auto prueba = [&] (double k) { std::vector<double> q (D);  for (size_t d = 0; d < D; ++d) q[d] = std::min (1.0, std::max (0.0, c[d] + k * (s[hi][d] - c[d])));  return q; };
        auto r = prueba (-1);  double fr = fun (real (r));  ++evals;
        if (fr < fs[lo]) { auto e = prueba (-2);  const double fe = fun (real (e));  ++evals;  if (fe < fr) { r = e;  fr = fe; } }
        if (fr < fs[hi]) { s[hi] = r;  fs[hi] = fr;  continue; }
        auto q = prueba (0.5);  const double fq = fun (real (q));  ++evals;
        if (fq < fs[hi]) { s[hi] = q;  fs[hi] = fq;  continue; }
        for (size_t i = 0; i <= D; ++i) if (i != lo) { for (size_t d = 0; d < D; ++d) s[i][d] = 0.5 * (s[i][d] + s[lo][d]);  fs[i] = fun (real (s[i]));  ++evals; }
    }
    size_t lo = 0;  for (size_t i = 1; i <= D; ++i) if (fs[i] < fs[lo]) lo = i;
    return { real (s[lo]), fs[lo], evals, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() };
}

static Juego aJuego (const std::vector<double>& x) { return { x[0], x[1], x[2], x[3], x[4], x.size() > 5 ? x[5] : 0.0 }; }

/** De los grupos a parametros fisicos, fijando lo que no se puede identificar. */
static void imprimeFisicos (const Juego& j, double V)
{
    Fisicos p;
    const double l = kPi * p.D, G = p.n1 * p.n1 / p.R1 + p.n2 * p.n2 / p.R2;
    p.a = V * p.n1 / (p.R1 * l * j.e);  p.k = j.kappa * p.a;  p.c = j.c;
    p.Ms = j.tau * l * p.a / (kMu0 * p.A * G);  p.alpha = j.alfa * p.a / p.Ms;
    std::printf ("   con n1, n2, R1, R2, D y A de la Tabla III:  Ms = %.4g   a = %.4g   k = %.4g   c = %.3f   alpha = %.3g\n", p.Ms, p.a, p.k, p.c, p.alpha);
}

static int sintetico()
{
    const Fisicos T;  const Grupos g = Grupos::desde (T);  const double V = 5;
    const Juego real { g.gEnt * V, g.tau, g.alfa, g.kappa, g.c, 0 };
    std::vector<Tono> datos;
    for (double f : { 30.0, 60.0, 120.0 }) for (double niv : { 0.2, 0.6, 1.0 })
    {
        Tono t;  t.f = f;  t.nivel = niv;  t.n = { 3, 5, 7, 9, 11 };  t.dB = armonicos (real, f, niv, t.n, 96000);
        datos.push_back (t);
    }
    std::printf ("Datos: 9 tonos simulados con la Tabla III (30, 60 y 120 Hz; 1, 3 y 5 V), armonicos 3 a 11\n");
    const std::vector<Rango> R { { 10, 1000, true }, { 0.005, 1, true }, { 0, 2.5, false }, { 0.1, 10, true }, { 0, 0.95, false } };
    auto fun = [&] (const std::vector<double>& x) { return costo (aJuego (x), datos, 48000, -90); };
    double peor = 0;
    for (unsigned sem : { 1u, 2u, 3u })
    {
        const auto r = pso (R, fun, 48, 120, sem);
        const Juego j = aJuego (r.x);
        const double e[] = { j.e / real.e - 1, j.tau / real.tau - 1, j.alfa / real.alfa - 1, j.kappa / real.kappa - 1, j.c / real.c - 1 };
        std::printf ("\nIntento %u: error %.4f dB en %.1f s (%lld simulaciones)\n", sem, r.f, r.seg, r.evals);
        std::printf ("   e %.4g (%+.2f %%)  tau %.4g (%+.2f %%)  alfa %.4g (%+.2f %%)  kappa %.4g (%+.2f %%)  c %.4g (%+.2f %%)\n",
                     j.e, 100 * e[0], j.tau, 100 * e[1], j.alfa, 100 * e[2], j.kappa, 100 * e[3], j.c, 100 * e[4]);
        imprimeFisicos (j, V);
        double m = 0;  for (double q : e) m = std::max (m, std::fabs (q));
        peor = sem == 1u ? m : std::max (peor, m);
    }
    std::printf ("\nPeor desviacion de un parametro en los tres intentos: %.2f %%\n", 100 * peor);
    return 0;
}

static int medicion (const char* archivo)
{
    std::ifstream f (archivo);  std::string linea;  std::vector<Tono> datos;  double a1 = 1;
    if (! f) { std::printf ("No se pudo abrir el archivo de datos\n");  return 1; }
    while (std::getline (f, linea))
    {
        if (linea.empty() || linea[0] == '#') continue;
        double fr, a;  int n;  char c;  std::istringstream s (linea);
        if (! (s >> fr >> c >> n >> c >> a)) continue;
        if (datos.empty() || datos.back().f != fr) { datos.push_back ({ fr, 1.0, {}, {} });  a1 = a; }
        if (n > 1 && n <= 21) { datos.back().n.push_back (n);  datos.back().dB.push_back (dB (a / a1)); }
    }
    const std::vector<Rango> RA { { 1, 3000, true }, { 1e-4, 10, true }, { 0, 2.5, false }, { 0.05, 20, true }, { 0, 0.95, false } };
    auto RB = RA;  RB.push_back ({ 1, 100, true });
    for (int caso = 0; caso < 2; ++caso)
    {
        auto fun = [&] (const std::vector<double>& x) { return costo (aJuego (x), datos, 192000, -60); };
        Resultado r;
        for (unsigned sem : { 1u, 2u }) { auto q = pso (caso ? RB : RA, fun, 48, 120, sem);  q.seg += r.seg;  q.evals += r.evals;  if (q.f < r.f) r = q; else { r.seg = q.seg;  r.evals = q.evals; } }
        const Juego j = aJuego (r.x);
        std::printf ("\n%s: error %.2f dB  (%.1f s, %lld simulaciones)\n", caso ? "Recorte del amplificador + transformador" : "Solo transformador", r.f, r.seg, r.evals);
        if (caso) std::printf ("   el tono supera el umbral de recorte en %.1f dB\n", dB (j.exceso));
        for (const auto& t : datos)
        {
            const auto s = armonicos (j, t.f, 1, t.n, 192000);
            std::printf ("   %6.0f Hz  medido:", t.f);
            for (size_t i = 0; i < std::min<size_t> (5, s.size()); ++i) std::printf (" %6.1f", t.dB[i]);
            std::printf ("   modelo:");
            for (size_t i = 0; i < std::min<size_t> (5, s.size()); ++i) std::printf (" %6.1f", s[i]);
            std::printf ("  dB\n");
        }
    }
    return 0;
}

int main (int argc, char** argv)
{
    if (argc >= 2 && std::strcmp (argv[1], "sintetico") == 0) return sintetico();
    if (argc >= 3 && std::strcmp (argv[1], "medicion") == 0)  return medicion (argv[2]);
    std::printf ("Uso: identificar sintetico | identificar medicion datos.csv\n");
    return 2;
}
