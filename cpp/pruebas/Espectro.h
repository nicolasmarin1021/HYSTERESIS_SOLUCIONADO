// Espectro.h - FFT minima y medidas de armonicos para las pruebas
#pragma once
#include "../nucleo/NucleoTransformador.h"
#include <complex>
#include <vector>

namespace espectro
{
using Comp = std::complex<double>;

inline void fft (std::vector<Comp>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t b = n >> 1;
        for (; j & b; b >>= 1) j ^= b;
        j ^= b;
        if (i < j) std::swap (a[i], a[j]);
    }
    for (size_t l = 2; l <= n; l <<= 1)
    {
        std::vector<Comp> w (l / 2);
        for (size_t k = 0; k < l / 2; ++k) w[k] = std::polar (1.0, -2.0 * trafo::kPi * double (k) / double (l));
        for (size_t i = 0; i < n; i += l)
            for (size_t k = 0; k < l / 2; ++k)
            {
                const Comp u = a[i + k], v = a[i + k + l / 2] * w[k];
                a[i + k] = u + v;  a[i + k + l / 2] = u - v;
            }
    }
}

struct Medida { double fund = 0, thd = 0, thd6 = 0, par = 0, impar = 0, alias = 0; std::vector<double> arm; };

/** y: potencia de 2 muestras con k0 periodos exactos de la fundamental. */
inline Medida mide (const std::vector<double>& y, int k0, double fs, double fmax = 20000.0)
{
    const int N = int (y.size());
    std::vector<Comp> Y (y.begin(), y.end());
    fft (Y);
    Medida m;
    m.fund = std::abs (Y[size_t (k0)]) * 2.0 / N;
    double h = 0, h6 = 0, p = 0, i = 0, al = 0;
    m.arm.push_back (0.0);
    for (int k = 1; k < N / 2; ++k)
    {
        const double f = k * fs / N, a = std::abs (Y[size_t (k)]) * 2.0 / N;
        if (k % k0 == 0) m.arm.push_back (a);
        if (f > fmax) continue;
        if (k % k0 == 0)
        {
            const int n = k / k0;
            if (n > 1) { h += a * a; (n % 2 ? i : p) += a * a; }
            if (n > 1 && n <= 6) h6 += a * a;
        }
        else if (f > 20.0) al += a * a;
    }
    m.thd = std::sqrt (h) / m.fund;   m.thd6 = std::sqrt (h6) / m.fund;
    m.par = std::sqrt (p) / m.fund;   m.impar = std::sqrt (i) / m.fund;
    m.alias = std::sqrt (al) / m.fund;
    return m;
}
inline double dB (double x) { return 20.0 * std::log10 (x + 1e-20); }
} // namespace espectro
