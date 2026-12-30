// Modelo16.h - el algoritmo de la tesis tal como esta planteado: 16 incognitas por
// muestra (69), Jacobiano (70)-(77) y region de confianza dogleg (el metodo de fsolve).
// Solo se usa como referencia para verificar y para comparar tiempos.
#pragma once
#include "../nucleo/NucleoTransformador.h"
#include <array>
#include <cstring>

namespace referencia
{
using trafo::Fisicos;
constexpr int N = 16;
using Vec = std::array<double, N>;
using Mat = std::array<std::array<double, N>, N>;

inline double L0 (double x) { return std::fabs (x) <= 1e-4 ? x / 3.0 : 1.0 / std::tanh (x) - 1.0 / x; }
inline double L1 (double x)
{
    if (std::fabs (x) <= 1e-4) return 1.0 / 3.0;
    const double ct = 1.0 / std::tanh (x);
    return 1.0 / (x * x) - ct * ct + 1.0;
}
inline double L2 (double x)
{
    if (std::fabs (x) <= 1e-3) return -2.0 / 15.0 * x;
    const double ct = 1.0 / std::tanh (x);
    return 2.0 * ct * (ct * ct - 1.0) - 2.0 / (x * x * x);
}

class Modelo16
{
public:
    /** signoTesis = true reproduce el signo de la ecuacion (63) tal como esta escrito. */
    Modelo16 (const Fisicos& fis, double fs, bool signoTesis = false) : p (fis)
    {
        const double T = 1.0 / fs, lD = trafo::kPi * p.D;
        const double w1 = trafo::kMu0 * p.A * p.n1, w2 = trafo::kMu0 * p.A * p.n2;
        double Mx[10][2] {}, Md[10][2] {};
        Mx[4][0] = -lD;  Mx[5][0] = -1.0 / p.a;  Mx[5][1] = -p.alpha / p.a;  Mx[6][1] = -1.0;
        Md[2][0] = Md[2][1] = -w1;  Md[3][0] = Md[3][1] = -w2;  Md[7][0] = -1.0;  Md[8][1] = -1.0;
        for (auto& f : S) f.fill (0.0);
        S[0][0] = 1;  S[1][1] = -1;  S[2][2] = 1;  S[3][3] = 1;  S[9][4] = -1;          // Mv
        S[1][6] = p.R1;  S[4][7] = p.n1;  S[4][8] = p.n2;  S[9][9] = p.R2;              // Mi
        for (int r = 0; r < 10; ++r)
            for (int j = 0; j < 2; ++j)
            {
                S[r][10 + j] = Md[r][j] / T + Mx[r][j] / 2;                             // (65)
                Mp[r][j]     = Md[r][j] / T - Mx[r][j] / 2;
            }
        for (int f = 0; f < 4; ++f) S[5 + f][12 + f] = 1;                               // Mq
        S[10][0] = 1;  S[10][1] = -1;  S[10][2] = -1;  S[11][3] = 1;  S[11][4] = -1;    // Tv
        S[12][5] = 1;  S[12][6] = -1;  S[13][6] = 1;  S[13][7] = -1;                    // Ti
        S[14][8] = 1;  S[14][9] = signoTesis ? -1.0 : 1.0;
        y.fill (0.0);
    }

    double procesa (double vs)
    {
        const double x0 = y[10], x1 = y[11];
        resuelve (vs, x0, x1);
        return y[3];                                                                    // v2
    }
    double campo() const          { return y[12] * p.a - p.alpha * y[13]; }
    double magnetizacion() const  { return y[13]; }

    long long iteraciones = 0, fallos = 0;

    // Todo queda publico: es una referencia para las pruebas, no codigo de produccion.
    double f (const Vec& v) const                                                       // (49)
    {
        const double q1 = v[12], q2 = v[13], q3 = v[14], q4 = v[15], nc = 1 - p.c;
        const double r = p.Ms * L0 (q1) - q2, d = q3 >= 0 ? 1.0 : -1.0, dM = d * r > 0 ? 1.0 : 0.0;
        const double den = nc * d * p.k - p.alpha * r;
        return nc * dM * r / den * q3 + p.c * p.Ms / p.a * (q3 + p.alpha * q4) * L1 (q1) - q4;
    }
    void residuo (const Vec& v, double vs, double x0, double x1, Vec& F) const
    {
        for (int r = 0; r < 15; ++r)
        {
            double s = 0;
            for (int c = 0; c < N; ++c) s += S[r][c] * v[c];
            if (r < 10) s -= Mp[r][0] * x0 + Mp[r][1] * x1;
            F[r] = s;
        }
        F[0] -= vs;
        F[15] = f (v);
    }
    void jacobiano (const Vec& v, Mat& J) const                                         // (70)-(77)
    {
        for (int r = 0; r < 15; ++r) J[r] = S[r];
        J[15].fill (0.0);
        const double q1 = v[12], q2 = v[13], q3 = v[14], q4 = v[15], nc = 1 - p.c;
        const double r = p.Ms * L0 (q1) - q2, d = q3 >= 0 ? 1.0 : -1.0, dM = d * r > 0 ? 1.0 : 0.0;
        const double den = nc * d * p.k - p.alpha * r, l1 = L1 (q1), l2 = L2 (q1), cma = p.c * p.Ms / p.a;
        const double g = nc * nc * dM * d * p.k / (den * den) * q3;
        J[15][12] = g * p.Ms * l1 + cma * (q3 + p.alpha * q4) * l2;
        J[15][13] = -g;
        J[15][14] = nc * dM * r / den + cma * l1;
        J[15][15] = cma * p.alpha * l1 - 1.0;
    }
    static bool lineal (Mat A, Vec b, Vec& x)
    {
        int per[N];
        for (int i = 0; i < N; ++i) per[i] = i;
        for (int c = 0; c < N; ++c)
        {
            int pv = c;
            for (int r = c + 1; r < N; ++r) if (std::fabs (A[r][c]) > std::fabs (A[pv][c])) pv = r;
            if (! (std::fabs (A[pv][c]) > 1e-300)) return false;
            if (pv != c) { std::swap (A[pv], A[c]); std::swap (b[pv], b[c]); }
            for (int r = c + 1; r < N; ++r)
            {
                const double m = A[r][c] / A[c][c];
                if (m == 0.0) continue;
                for (int k = c; k < N; ++k) A[r][k] -= m * A[c][k];
                b[r] -= m * b[c];
            }
        }
        for (int r = N - 1; r >= 0; --r)
        {
            double s = b[r];
            for (int k = r + 1; k < N; ++k) s -= A[r][k] * x[k];
            x[r] = s / A[r][r];
        }
        return true;
    }
    static double norma (const Vec& v) { double s = 0; for (double a : v) s += a * a; return std::sqrt (s); }

    void resuelve (double vs, double x0, double x1)
    {
        constexpr double tol = 1e-11;
        Vec v = y, F, fila, col, pn, paso, vn, Fn;
        Mat J, Js;
        jacobiano (v, J);
        for (int r = 0; r < N; ++r)
        {
            double mx = 1e-300;
            for (int c = 0; c < N; ++c) mx = std::max (mx, std::fabs (J[r][c]));
            fila[r] = 1.0 / mx;
        }
        for (int c = 0; c < N; ++c)
        {
            double mx = 1e-300;
            for (int r = 0; r < N; ++r) mx = std::max (mx, std::fabs (J[r][c] * fila[r]));
            col[c] = 1.0 / mx;
        }
        residuo (v, vs, x0, x1, F);
        for (int r = 0; r < N; ++r) F[r] *= fila[r];
        const double n0 = norma (F);
        double radio = 1e12;
        for (int it = 1; it <= 200; ++it)
        {
            const double nF = norma (F);
            if (nF <= tol * (1 + n0) * 1e-3 || nF < 1e-14) { y = v; return; }
            ++iteraciones;
            for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) Js[r][c] = J[r][c] * fila[r] * col[c];
            Vec b;
            for (int r = 0; r < N; ++r) b[r] = -F[r];
            pn.fill (0.0);
            if (! lineal (Js, b, pn)) { ++fallos; y = v; return; }
            const double npn = norma (pn);
            if (npn <= radio) paso = pn;
            else
            {
                Vec g {}, Jg {};
                for (int c = 0; c < N; ++c) for (int r = 0; r < N; ++r) g[c] += Js[r][c] * F[r];
                for (int r = 0; r < N; ++r) for (int c = 0; c < N; ++c) Jg[r] += Js[r][c] * g[c];
                double gg = 0, jj = 0;
                for (int i = 0; i < N; ++i) { gg += g[i] * g[i]; jj += Jg[i] * Jg[i]; }
                const double t = -gg / std::max (jj, 1e-300);
                Vec pc; for (int i = 0; i < N; ++i) pc[i] = t * g[i];
                const double npc = norma (pc);
                if (npc >= radio) for (int i = 0; i < N; ++i) paso[i] = pc[i] * radio / npc;
                else
                {
                    double aa = 0, bb = 0; const double cc = npc * npc - radio * radio;
                    for (int i = 0; i < N; ++i) { const double d = pn[i] - pc[i]; aa += d * d; bb += 2 * pc[i] * d; }
                    const double q = (-bb + std::sqrt (std::max (bb * bb - 4 * aa * cc, 0.0))) / (2 * aa);
                    for (int i = 0; i < N; ++i) paso[i] = pc[i] + (pn[i] - pc[i]) * q;
                }
            }
            for (int i = 0; i < N; ++i) vn[i] = v[i] + paso[i] * col[i];
            residuo (vn, vs, x0, x1, Fn);
            Vec Fl = F;
            for (int r = 0; r < N; ++r) { Fn[r] *= fila[r]; for (int c = 0; c < N; ++c) Fl[r] += Js[r][c] * paso[c]; }
            const double nFn = norma (Fn), pred = nF - norma (Fl), np = norma (paso);
            double rho = pred > 0 ? (nF - nFn) / pred : -1.0;
            if (! std::isfinite (nFn)) rho = -1.0;
            Vec ve; for (int i = 0; i < N; ++i) ve[i] = v[i] / col[i];
            if (rho > 1e-4)
            {
                v = vn; F = Fn;
                jacobiano (v, J);
                if (rho > 0.75) radio = std::max (radio, 2 * np); else if (rho < 0.25) radio = 0.25 * np;
                if (np <= tol * (1 + norma (ve))) { y = v; return; }
            }
            else
            {
                radio = 0.25 * std::min (np, radio);
                if (np <= 1e-15 * (1 + norma (ve))) { if (nFn >= 1e-6 * (1 + n0)) ++fallos; y = v; return; }
            }
        }
        ++fallos;
        y = v;
    }

    Fisicos p;
    Mat S {};
    double Mp[10][2] {};
    Vec y {};
};
} // namespace referencia
