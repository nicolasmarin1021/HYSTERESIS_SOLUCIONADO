#include "Editor.h"
#include <cstring>

// ------------------------------------------------------------------ perilla
Perilla::Perilla (juce::AudioProcessorValueTreeState& s, const char* parametro, const char* nombre, const char* ayuda)
{
    control.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    control.setRotaryParameters (juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    control.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 82, 18);
    control.setTooltip (u8 (ayuda));
    control.setTitle (u8 (nombre));
    control.setWantsKeyboardFocus (true);
    addAndMakeVisible (control);
    titulo.setText (u8 (nombre), juce::dontSendNotification);
    titulo.setJustificationType (juce::Justification::centred);
    titulo.setFont (letra (13.0f));
    titulo.setColour (juce::Label::textColourId, color::suave);
    titulo.setBorderSize ({});
    titulo.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (titulo);
    enlace = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (s, parametro, control);
    auto* p = s.getParameter (parametro);
    const auto unidad = p->getLabel();
    control.setTextValueSuffix (unidad.isEmpty() ? juce::String() : " " + unidad);
    control.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}
void Perilla::resized()
{
    auto r = getLocalBounds();
    titulo.setBounds (r.removeFromTop (16));
    control.setBounds (r);
}

// ------------------------------------------------------------------ grafica
void GraficaLazo::fijaReferencia (std::vector<juce::Point<float>> p, float a) { referencia = std::move (p);  alcance = a;  repaint(); }
void GraficaLazo::fijaSenal (const std::vector<juce::Point<float>>& p)        { senal = p;  repaint(); }

void GraficaLazo::paint (juce::Graphics& g)
{
    const auto total = getLocalBounds().toFloat();
    const auto z = total.withTrimmedLeft (34.0f).withTrimmedBottom (32.0f).withTrimmedTop (6.0f).withTrimmedRight (6.0f);
    g.setColour (color::hoja);
    g.fillRect (z);
    auto px = [&] (float h) { return z.getCentreX() + h / alcance * z.getWidth() * 0.5f; };
    auto py = [&] (float m) { return z.getCentreY() - m / 1.1f * z.getHeight() * 0.5f; };

    for (int i = -20; i <= 20; ++i)
    {
        g.setColour (i % 5 == 0 ? color::mayor : color::menor);
        const float x = px (alcance * float (i) / 20.0f);
        g.drawVerticalLine (juce::roundToInt (x), z.getY(), z.getBottom());
    }
    for (int i = -11; i <= 11; ++i)
    {
        g.setColour (i % 5 == 0 ? color::mayor : color::menor);
        g.drawHorizontalLine (juce::roundToInt (py (0.1f * float (i))), z.getX(), z.getRight());
    }
    g.setColour (color::suave);
    g.drawLine (px (0), z.getY(), px (0), z.getBottom(), 1.0f);
    g.drawLine (z.getX(), py (0), z.getRight(), py (0), 1.0f);
    g.setColour (color::tinta);
    g.drawRect (z, 1.0f);

    g.setFont (letra (12.0f));
    for (float m : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
        g.drawText (m == 0.0f ? juce::String ("0") : juce::String (m, 1), juce::Rectangle<float> (0.0f, py (m) - 7.0f, 29.0f, 14.0f), juce::Justification::centredRight, false);
    for (int i = -2; i <= 2; ++i)
    {
        const float h = alcance * float (i) * 0.5f;
        auto c = juce::Rectangle<float> (px (h) - 30.0f, z.getBottom() + 2.0f, 60.0f, 14.0f);
        if (i == -2) c.setX (z.getX());
        if (i == 2)  c.setX (z.getRight() - 60.0f);
        g.drawText (juce::String (juce::roundToInt (h)), c, i == -2 ? juce::Justification::centredLeft : (i == 2 ? juce::Justification::centredRight : juce::Justification::centred), false);
    }
    g.setColour (color::suave);
    g.drawText (u8 ("Campo H (A/m)"), juce::Rectangle<float> (z.getX(), z.getBottom() + 16.0f, z.getWidth(), 14.0f), juce::Justification::centred, false);
    g.drawText (u8 ("M / Ms"), juce::Rectangle<float> (z.getX() + 6.0f, z.getY() + 4.0f, 60.0f, 14.0f), juce::Justification::centredLeft, false);

    juce::Graphics::ScopedSaveState guarda (g);
    g.reduceClipRegion (z.reduced (1.0f).toNearestInt());
    auto traza = [&] (const std::vector<juce::Point<float>>& p, size_t desde, size_t hasta)
    {
        juce::Path t;
        const float lim = 3.0f * alcance;
        for (size_t i = desde; i < hasta; ++i)
        {
            const juce::Point<float> q (px (juce::jlimit (-lim, lim, p[i].x)), py (p[i].y));
            if (i == desde) t.startNewSubPath (q); else t.lineTo (q);
        }
        return t;
    };
    if (referencia.size() > 1)
    {
        g.setColour (color::tinta);
        g.strokePath (traza (referencia, 0, referencia.size()), juce::PathStrokeType (1.2f));
    }
    if (senal.size() > 8)                               // lo mas viejo, mas tenue
    {
        const size_t n = senal.size(), partes = 6;
        for (size_t k = 0; k < partes; ++k)
        {
            g.setColour (color::cobre.withAlpha (0.18f + 0.82f * float (k + 1) / float (partes)));
            g.strokePath (traza (senal, k * n / partes, juce::jmin (n, (k + 1) * n / partes + 1)), juce::PathStrokeType (2.0f));
        }
    }
    // leyenda junto a las curvas
    auto leyenda = [&] (float y, juce::Colour c, float grosor, const juce::String& t)
    {
        const float x1 = z.getRight() - 12.0f;
        g.setColour (c);
        g.drawLine (x1 - 18.0f, y, x1, y, grosor);
        g.setColour (color::tinta);
        g.drawText (t, juce::Rectangle<float> (x1 - 230.0f, y - 8.0f, 206.0f, 16.0f), juce::Justification::centredRight, false);
    };
    leyenda (z.getBottom() - 30.0f, color::tinta, 1.2f, u8 ("50 Hz a 0 dBFS"));
    leyenda (z.getBottom() - 14.0f, color::cobre, 2.0f, u8 ("tu señal"));
}

// ------------------------------------------------------------------ ventana
Editor::Editor (Procesador& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&estilo);
    addAndMakeVisible (lienzo);
    lienzo.addAndMakeVisible (grafica);

    struct D { const char* par; const char* nombre; const char* ayuda; };
    const D d[] = {
        { id::entrada,   "Entrada",        "Volumen con que la señal llega al transformador. 0 dBFS equivale a 5 V." },
        { id::salida,    "Salida",         "Volumen final." },
        { id::mezcla,    "Mezcla",         "0 % es la señal limpia y 100 % es solo el transformador." },
        { id::ms,        "Saturación Ms",  "Magnetización máxima del núcleo. Más alta: satura más tarde." },
        { id::a,         "Forma a",        "Más baja: la curva satura de golpe. Más alta: curva más recta y suave." },
        { id::k,         "Pérdidas k",     "Abre el lazo: más histéresis." },
        { id::c,         "Reversible c",   "Más alto: el lazo se cierra y el núcleo pierde menos." },
        { id::alfa,      "Acople α·10⁵",   "Ayuda entre dominios magnéticos: vuelve más empinada la curva." },
        { id::area,      "Sección",        "Tamaño del núcleo. Más pequeño: los graves saturan antes." },
        { id::r1,        "R fuente",       "Más alta: más distorsión y menos graves." },
        { id::r2,        "R carga",        "Lo que se conecta a la salida del transformador." },
        { id::asimetria, "Asimetría",      "Corriente continua en el núcleo: agrega armónicos pares." },
        { id::umbral,    "Umbral",         "Nivel al que recorta el amplificador, si el recorte está encendido." } };
    for (const auto& q : d) lienzo.addAndMakeVisible (perillas.add (new Perilla (p.estado, q.par, q.nombre, q.ayuda)));

    compensar.setButtonText (u8 ("Compensar nivel"));
    compensar.setTooltip (u8 ("Baja la salida lo mismo que subes la entrada, para comparar sin cambiar de volumen."));
    recorte.setButtonText (u8 ("Recorte"));
    recorte.setTooltip (u8 ("Recorte del amplificador antes del transformador. Es lo que produjo los armónicos medidos en la tesis."));
    lienzo.addAndMakeVisible (compensar);
    lienzo.addAndMakeVisible (recorte);
    enCompensar = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.estado, id::compensar, compensar);
    enRecorte   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (p.estado, id::recorte, recorte);

    sobre.addItemList ({ "1x", "2x", "4x", "8x" }, 1);
    sobre.setTitle ("Sobremuestreo");
    sobre.setTooltip (u8 ("Más alto: menos aliasing y más consumo. 2x basta sin recorte; con recorte usa 4x u 8x."));
    lienzo.addAndMakeVisible (sobre);
    enSobre = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (p.estado, id::sobremuestreo, sobre);

    int i = 1;
    for (const auto& q : parametros::fabrica()) preajustes.addItem (u8 (q.nombre), i++);
    preajustes.setTextWhenNothingSelected (u8 ("Ajustes de fábrica"));
    preajustes.setTitle (u8 ("Ajustes de fábrica"));
    preajustes.onChange = [this] { if (preajustes.getSelectedId() > 0) proc.aplicaPreajuste (preajustes.getSelectedId() - 1); };
    lienzo.addAndMakeVisible (preajustes);

    sendLookAndFeelChange();                            // rehace los cuadros de texto con este estilo
    proc.ventanaAbierta = true;
    recalcula();
    setResizable (true, true);
    if (auto* c = getConstrainer()) { c->setFixedAspectRatio (double (ancho) / alto);  c->setMinimumWidth (ancho * 7 / 10);  c->setMaximumWidth (ancho * 2); }
    setSize (ancho, alto);
    startTimerHz (30);
}

Editor::~Editor()
{
    proc.ventanaAbierta = false;
    stopTimer();
    setLookAndFeel (nullptr);
}

void Editor::paint (juce::Graphics& g) { g.fillAll (color::papel); }

void Editor::resized()
{
    lienzo.setBounds (0, 0, ancho, alto);
    lienzo.setTransform (juce::AffineTransform::scale (float (getWidth()) / float (ancho)));

    preajustes.setBounds (446, 18, 270, 26);
    sobre.setBounds (834, 18, 60, 26);
    grafica.setBounds (14, 62, 406, 382);

    const int x0 = 440, dx = 92, w = 92, h = 116;
    auto pon = [&] (int k, int col, int y) { perillas[k]->setBounds (x0 + col * dx, y, w, h); };
    pon (0, 0, 86);   pon (1, 1, 86);   pon (2, 2, 86);
    compensar.setBounds (x0 + 3 * dx + 6, 92, 160, 22);
    for (int k = 0; k < 5; ++k) pon (3 + k, k, 246);
    pon (8, 0, 406);  pon (9, 1, 406);  pon (10, 2, 406);
    pon (12, 3, 406); pon (11, 4, 406);
    recorte.setBounds (x0 + 3 * dx + 96, 382, 86, 20);
}

/** THD (armonicos 2 a 15) de un tono a 0 dBFS con los ajustes actuales. */
double Editor::distorsion (const trafo::Ajustes& j, double f)
{
    constexpr int M = 961, ciclos = 6;
    trafo::Transformador<double> x;
    const auto g = trafo::Grupos::desde (trafo::Cadena::limita (j.fis));
    x.prepara (g, f * M);
    x.fijaEstado (j.polarizacion, 0.3 * j.polarizacion / (1.0 + 0.3 * j.polarizacion));
    std::array<double, size_t (M)> y {};
    for (int i = 0; i < ciclos * M; ++i)
    {
        double v = j.voltiosEscala * j.entrada * std::cos (2.0 * trafo::kPi * i / M);
        if (j.recorte) v = juce::jlimit (-j.umbral, j.umbral, v);
        const double s = x.procesa (v, j.polarizacion);
        if (i >= (ciclos - 1) * M) y[size_t (i - (ciclos - 1) * M)] = s;
    }
    double a1 = 1e-30, sum = 0;
    for (int n = 1; n <= 15; ++n)
    {
        double a = 0, b = 0;
        for (int i = 0; i < M; ++i) { const double t = 2.0 * trafo::kPi * (n * i % M) / M;  a += y[size_t (i)] * std::cos (t);  b += y[size_t (i)] * std::sin (t); }
        if (n == 1) a1 += a * a + b * b; else sum += a * a + b * b;
    }
    return 100.0 * std::sqrt (sum / a1);
}

void Editor::recalcula()
{
    const auto j = proc.lector.ajustes();
    auto igual = [] (const trafo::Ajustes& a, const trafo::Ajustes& b)
    {
        return a.fis.Ms == b.fis.Ms && a.fis.a == b.fis.a && a.fis.k == b.fis.k && a.fis.c == b.fis.c && a.fis.alpha == b.fis.alpha
            && a.fis.A == b.fis.A && a.fis.R1 == b.fis.R1 && a.fis.R2 == b.fis.R2 && a.entrada == b.entrada
            && a.recorte == b.recorte && a.umbral == b.umbral && a.polarizacion == b.polarizacion;
    };
    if (! primera && igual (j, ultimo)) return;
    primera = false;
    ultimo = j;
    perillas.getLast()->setEnabled (j.recorte);         // el umbral solo sirve con el recorte encendido

    const auto fis = trafo::Cadena::limita (j.fis);
    const auto g = trafo::Grupos::desde (fis);
    corte  = g.corteGraves();
    acople = g.alfa;
    const double V = j.recorte ? juce::jmin (j.voltiosEscala * j.entrada, j.umbral) : j.voltiosEscala * j.entrada;
    fSat = V / (2.0 * trafo::kPi * 0.8 * fis.n1 * fis.A * trafo::kMu0 * fis.Ms);
    const double fr[] = { 50.0, 100.0, 1000.0 };
    for (int i = 0; i < 3; ++i) thd[i] = distorsion (j, fr[i]);

    // lazo de referencia: 50 Hz a 0 dBFS
    std::vector<juce::Point<float>> p;
    constexpr int M = 960;
    trafo::Transformador<double> x;
    x.prepara (g, 50.0 * M);
    x.fijaEstado (j.polarizacion, 0.3 * j.polarizacion / (1.0 + 0.3 * j.polarizacion));
    for (int i = 0; i < 5 * M; ++i)
    {
        double v = j.voltiosEscala * j.entrada * std::cos (2.0 * trafo::kPi * i / M);
        if (j.recorte) v = juce::jlimit (-j.umbral, j.umbral, v);
        x.procesa (v, j.polarizacion);
        if (i >= 4 * M - 1) p.emplace_back (float (x.campo() * fis.a), float (x.magnetizacion()));
    }
    double alcance = 10.0;
    for (double b = 1.0; b < 1e5; b *= 10.0)
        for (double q : { 1.0, 2.0, 5.0 })
            if (q * b >= 4.0 * fis.a + 2.0 * fis.k) { alcance = q * b;  b = 1e9;  break; }
    grafica.fijaReferencia (std::move (p), float (alcance));
}

void Editor::timerCallback()
{
    recalcula();
    std::vector<juce::Point<float>> p;
    const auto n = proc.traza.lee (p, juce::roundToInt (0.5 * 0.05 * juce::jmax (8000.0, proc.getSampleRate())));
    quieto = n == puntosVistos ? quieto + 1 : 0;
    puntosVistos = n;
    if (quieto > 15) p.clear();                         // el audio esta detenido
    grafica.fijaSenal (p);

    auto baja = [] (float& v, std::atomic<float>& pico) { const float x = pico.exchange (0.0f);  v = juce::jmax (x, v * 0.88f); };
    baja (nivelE, proc.picoEntrada);
    baja (nivelS, proc.picoSalida);
    lienzo.repaint (718, 118, 180, 60);
    lienzo.repaint (14, 446, 410, 120);
}

void Editor::pinta (juce::Graphics& g)
{
    g.setColour (color::tinta);
    g.setFont (letra (24.0f, true));
    g.drawText ("Trafo JA", 20, 14, 120, 30, juce::Justification::centredLeft, false);
    g.setFont (letra (14.0f));
    g.setColour (color::suave);
    g.drawText (u8 ("Transformador con histéresis"), 128, 18, 260, 26, juce::Justification::centredLeft, false);
    g.drawText ("Sobremuestreo", 722, 18, 106, 26, juce::Justification::centredRight, false);

    auto grupo = [&] (const char* t, int x, int y, int w)
    {
        g.setColour (color::tinta);
        g.setFont (letra (15.0f, true));
        g.drawText (u8 (t), x, y, w, 18, juce::Justification::centredLeft, false);
        g.drawHorizontalLine (y + 20, float (x), float (x + w));
    };
    grupo ("Señal", 446, 58, 448);
    grupo ("Núcleo", 446, 222, 448);
    grupo ("Circuito", 446, 382, 258);
    grupo ("Amplificador", 722, 382, 172);

    // medidores
    auto medidor = [&] (int y, const char* t, float v)
    {
        const float db = juce::Decibels::gainToDecibels (v, -60.0f);
        const juce::Rectangle<float> r (776.0f, float (y) + 4.0f, 72.0f, 8.0f);
        g.setFont (letra (13.0f));
        g.setColour (color::suave);
        g.drawText (u8 (t), 722, y, 52, 16, juce::Justification::centredLeft, false);
        g.setColour (color::hoja);   g.fillRect (r);
        g.setColour (db > -0.1f ? color::cobre : color::azul);
        g.fillRect (r.withWidth (r.getWidth() * juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f)));
        g.setColour (color::suave);  g.drawRect (r, 1.0f);
        g.setColour (color::tinta);
        g.drawText (db <= -59.9f ? u8 ("−∞") : fijo (db, 1), 850, y, 44, 16, juce::Justification::centredRight, false);
    };
    medidor (126, "Entrada", nivelE);
    medidor (148, "Salida", nivelS);

    // hoja de datos calculada
    auto dato = [&] (int x, int y, int w, const juce::String& t, const juce::String& v)
    {
        g.setFont (letra (13.0f));
        g.setColour (color::suave);
        g.drawText (t, x, y, w, 16, juce::Justification::centredLeft, false);
        g.setFont (letra (17.0f, true));
        g.setColour (color::tinta);
        g.drawText (v, x, y + 16, w, 20, juce::Justification::centredLeft, false);
    };
    auto hz  = [] (double f) { return f >= 1000.0 ? fijo (f / 1000.0, 2) + " kHz" : fijo (f, f < 100.0 ? 1 : 0) + " Hz"; };
    auto pct = [] (double p) { return (p >= 10.0 ? fijo (p, 0) : p >= 0.1 ? fijo (p, 1) : p >= 0.01 ? fijo (p, 2) : juce::String ("<0.01")) + " %"; };
    dato (48, 458, 120, u8 ("Corte de graves"), hz (corte));
    dato (178, 458, 130, u8 ("Satura por debajo de"), hz (fSat));
    dato (318, 458, 100, u8 ("α·Ms/a (máx. 2.5)"), fijo (acople, 2));
    dato (48, 502, 120, u8 ("Distorsión a 50 Hz"), pct (thd[0]));
    dato (178, 502, 130, u8 ("Distorsión a 100 Hz"), pct (thd[1]));
    dato (318, 502, 110, u8 ("Distorsión a 1 kHz"), pct (thd[2]));
    g.setFont (letra (12.0f));
    g.setColour (color::suave);
    g.drawText (u8 ("Saturación y distorsión calculadas para un tono a 0 dBFS."), 48, 545, 380, 14, juce::Justification::centredLeft, false);
}
