// Vectores.h - numeros de 1 o 2 carriles, para escribir el algoritmo una sola vez.
//
//   double : un canal
//   Par    : dos canales a la vez (izquierdo y derecho) con SSE2, que existe en
//            todos los procesadores de 64 bits. Cuesta lo mismo que un canal.
#pragma once
#include <algorithm>
#include <cmath>

#if defined(_M_X64) || defined(__x86_64__) || defined(__SSE2__)
 #include <emmintrin.h>
 #define TRAFO_SSE2 1
#else
 #define TRAFO_SSE2 0
#endif

#if defined(_MSC_VER)
 #define TRAFO_INLINE __forceinline
#else
 #define TRAFO_INLINE inline __attribute__((always_inline))
#endif

namespace trafo
{
// ------------------------------------------------------------------ un carril
TRAFO_INLINE double maximo (double a, double b)               { return a > b ? a : b; }
TRAFO_INLINE double minimo (double a, double b)               { return a < b ? a : b; }
TRAFO_INLINE double absoluto (double a)                       { return std::fabs (a); }
TRAFO_INLINE double elige (bool m, double si, double no)      { return m ? si : no; }
TRAFO_INLINE bool   todos (bool m)                            { return m; }
TRAFO_INLINE bool   une (bool a, bool b)                      { return a || b; }
TRAFO_INLINE double conSignoDe (double magnitud, double s)    { return std::copysign (magnitud, s); }

template <class V> struct Carriles;
template <> struct Carriles<double>
{
    static constexpr int n = 1;
    TRAFO_INLINE static double carga (const double* p)        { return *p; }
    TRAFO_INLINE static void   guarda (double v, double* p)   { *p = v; }
};

// ------------------------------------------------------------------ dos carriles
#if TRAFO_SSE2
struct Mascara { __m128d v; };

struct Par
{
    __m128d v;
    TRAFO_INLINE Par() : v (_mm_setzero_pd()) {}
    TRAFO_INLINE Par (double x) : v (_mm_set1_pd (x)) {}
    TRAFO_INLINE Par (double a, double b) : v (_mm_set_pd (b, a)) {}
    TRAFO_INLINE explicit Par (__m128d x) : v (x) {}
};
TRAFO_INLINE Par operator+ (Par a, Par b)       { return Par (_mm_add_pd (a.v, b.v)); }
TRAFO_INLINE Par operator- (Par a, Par b)       { return Par (_mm_sub_pd (a.v, b.v)); }
TRAFO_INLINE Par operator* (Par a, Par b)       { return Par (_mm_mul_pd (a.v, b.v)); }
TRAFO_INLINE Par operator/ (Par a, Par b)       { return Par (_mm_div_pd (a.v, b.v)); }
TRAFO_INLINE Par operator- (Par a)              { return Par (_mm_xor_pd (a.v, _mm_set1_pd (-0.0))); }
TRAFO_INLINE Mascara operator<  (Par a, Par b)  { return { _mm_cmplt_pd (a.v, b.v) }; }
TRAFO_INLINE Mascara operator<= (Par a, Par b)  { return { _mm_cmple_pd (a.v, b.v) }; }
TRAFO_INLINE Mascara operator>  (Par a, Par b)  { return { _mm_cmpgt_pd (a.v, b.v) }; }
TRAFO_INLINE Mascara operator&  (Mascara a, Mascara b) { return { _mm_and_pd (a.v, b.v) }; }
TRAFO_INLINE Par  maximo (Par a, Par b)         { return Par (_mm_max_pd (a.v, b.v)); }
TRAFO_INLINE Par  minimo (Par a, Par b)         { return Par (_mm_min_pd (a.v, b.v)); }
// Ojo: el valor absoluto habitual con _mm_andnot_pd hace que MSVC 14.44 (VS 2022) genere
// codigo incorrecto al optimizar: recalcula "sn - s" despues de haber cambiado s.
// Con max (x, -x) no ocurre. La prueba 7 de prueba_nucleo vigila que no vuelva.
TRAFO_INLINE Par  absoluto (Par a)              { return Par (_mm_max_pd (a.v, _mm_sub_pd (_mm_setzero_pd(), a.v))); }
TRAFO_INLINE Par  elige (Mascara m, Par si, Par no)
{
    return Par (_mm_or_pd (_mm_and_pd (m.v, si.v), _mm_andnot_pd (m.v, no.v)));
}
TRAFO_INLINE bool todos (Mascara m)             { return _mm_movemask_pd (m.v) == 3; }
TRAFO_INLINE Mascara une (Mascara a, Mascara b) { return { _mm_or_pd (a.v, b.v) }; }
/** mag debe ser >= 0. */
TRAFO_INLINE Par  conSignoDe (Par mag, Par s)
{
    return Par (_mm_or_pd (mag.v, _mm_and_pd (_mm_set1_pd (-0.0), s.v)));
}
#else
struct Mascara { bool a, b; };
struct Par
{
    double a = 0, b = 0;
    Par() = default;
    Par (double x) : a (x), b (x) {}
    Par (double x, double y) : a (x), b (y) {}
};
TRAFO_INLINE Par operator+ (Par x, Par y)       { return { x.a + y.a, x.b + y.b }; }
TRAFO_INLINE Par operator- (Par x, Par y)       { return { x.a - y.a, x.b - y.b }; }
TRAFO_INLINE Par operator* (Par x, Par y)       { return { x.a * y.a, x.b * y.b }; }
TRAFO_INLINE Par operator/ (Par x, Par y)       { return { x.a / y.a, x.b / y.b }; }
TRAFO_INLINE Par operator- (Par x)              { return { -x.a, -x.b }; }
TRAFO_INLINE Mascara operator<  (Par x, Par y)  { return { x.a <  y.a, x.b <  y.b }; }
TRAFO_INLINE Mascara operator<= (Par x, Par y)  { return { x.a <= y.a, x.b <= y.b }; }
TRAFO_INLINE Mascara operator>  (Par x, Par y)  { return { x.a >  y.a, x.b >  y.b }; }
TRAFO_INLINE Mascara operator&  (Mascara x, Mascara y) { return { x.a && y.a, x.b && y.b }; }
TRAFO_INLINE Par  maximo (Par x, Par y)         { return { maximo (x.a, y.a), maximo (x.b, y.b) }; }
TRAFO_INLINE Par  minimo (Par x, Par y)         { return { minimo (x.a, y.a), minimo (x.b, y.b) }; }
TRAFO_INLINE Par  absoluto (Par x)              { return { std::fabs (x.a), std::fabs (x.b) }; }
TRAFO_INLINE Par  elige (Mascara m, Par s, Par n) { return { m.a ? s.a : n.a, m.b ? s.b : n.b }; }
TRAFO_INLINE bool todos (Mascara m)             { return m.a && m.b; }
TRAFO_INLINE Mascara une (Mascara x, Mascara y) { return { x.a || y.a, x.b || y.b }; }
TRAFO_INLINE Par  conSignoDe (Par m, Par s)     { return { std::copysign (m.a, s.a), std::copysign (m.b, s.b) }; }
#endif

template <> struct Carriles<Par>
{
    static constexpr int n = 2;
   #if TRAFO_SSE2
    TRAFO_INLINE static Par  carga (const double* p)          { return Par (_mm_loadu_pd (p)); }
    TRAFO_INLINE static void guarda (Par v, double* p)        { _mm_storeu_pd (p, v.v); }
   #else
    TRAFO_INLINE static Par  carga (const double* p)          { return { p[0], p[1] }; }
    TRAFO_INLINE static void guarda (Par v, double* p)        { p[0] = v.a; p[1] = v.b; }
   #endif
};
} // namespace trafo
