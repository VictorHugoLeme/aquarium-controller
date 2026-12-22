#include "circadian_colors.h"

// Keyframes: posição no tempo, RGB fixo e W como fração do W do platô
// (assim o canal branco sobe/desce de forma monotônica até o valor configurado).
// Marcadores especiais de cor
static const int16_t KF_PLATO = -1;
static const int16_t KF_NOITE = -2;

struct KeyframeDef {
  float p;
  int16_t especial; // 0 = usa rgb/wFrac; KF_PLATO / KF_NOITE = cor dinâmica
  uint8_t r, g, b;
  float wFrac;
};

static const KeyframeDef NASCER[] = {
  {0.00f, 0,        0xff, 0x28, 0x00, 0.00f}, // brasa
  {0.25f, 0,        0xff, 0x6a, 0x08, 0.00f}, // laranja
  {0.50f, 0,        0xff, 0xa8, 0x48, 0.15f}, // dourado
  {0.75f, 0,        0xff, 0xd8, 0xa8, 0.60f}, // branco quente
  {1.00f, KF_PLATO, 0,    0,    0,    0.00f}, // platô
};

static const KeyframeDef POR[] = {
  {0.00f, KF_PLATO, 0,    0,    0,    0.00f}, // platô
  {0.25f, 0,        0xff, 0xd8, 0xa8, 0.60f}, // branco quente
  {0.50f, 0,        0xff, 0xa0, 0x40, 0.10f}, // dourado
  {0.70f, 0,        0xff, 0x4a, 0x10, 0.00f}, // laranja-avermelhado
  {0.85f, 0,        0x2a, 0x1c, 0x78, 0.00f}, // índigo (hora azul; evita magenta)
  {1.00f, KF_NOITE, 0,    0,    0,    0.00f}, // luz noturna
};

template <uint8_t N>
static ColorRGBW avaliar(const KeyframeDef (&defs)[N], float progresso, ColorRGBW plato, ColorRGBW noite) {
  GradientStop stops[N];
  for (uint8_t i = 0; i < N; i++) {
    const KeyframeDef& d = defs[i];
    ColorRGBW c;
    if (d.especial == KF_PLATO) c = plato;
    else if (d.especial == KF_NOITE) c = noite;
    else c = {d.r, d.g, d.b, (uint8_t)(plato.w * d.wFrac + 0.5f)};
    stops[i] = {d.p, c};
  }
  return corNoGradiente(stops, N, progresso);
}

ColorRGBW corNascerDoSol(float progresso, ColorRGBW plato) {
  return avaliar(NASCER, progresso, plato, plato);
}

ColorRGBW corPorDoSol(float progresso, ColorRGBW plato, ColorRGBW noite) {
  return avaliar(POR, progresso, plato, noite);
}
