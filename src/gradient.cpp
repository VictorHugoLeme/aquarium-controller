#include "gradient.h"

static float limitar01(float v) {
  if (!(v >= 0.0f)) return 0.0f; // também trata NaN
  if (v > 1.0f) return 1.0f;
  return v;
}

static uint8_t lerpByte(uint8_t a, uint8_t b, float t) {
  float v = (float)a + ((float)b - (float)a) * t;
  return (uint8_t)(v + 0.5f);
}

uint8_t prepararGradiente(GradientStop* stops, uint8_t n) {
  if (n > GRADIENTE_MAX_STOPS) n = GRADIENTE_MAX_STOPS;
  for (uint8_t i = 0; i < n; i++) stops[i].p = limitar01(stops[i].p);

  // Insertion sort estável (n <= 8)
  for (uint8_t i = 1; i < n; i++) {
    GradientStop atual = stops[i];
    int j = i - 1;
    while (j >= 0 && stops[j].p > atual.p) {
      stops[j + 1] = stops[j];
      j--;
    }
    stops[j + 1] = atual;
  }
  return n;
}

ColorRGBW corNoGradiente(const GradientStop* stops, uint8_t n, float x) {
  if (n == 0) return {0, 0, 0, 0};
  x = limitar01(x);
  if (n == 1 || x <= stops[0].p) return stops[0].c;
  if (x >= stops[n - 1].p) return stops[n - 1].c;

  for (uint8_t i = 1; i < n; i++) {
    if (x <= stops[i].p) {
      const GradientStop& a = stops[i - 1];
      const GradientStop& b = stops[i];
      float faixa = b.p - a.p;
      float t = (faixa > 0.0f) ? (x - a.p) / faixa : 1.0f;
      return {
        lerpByte(a.c.r, b.c.r, t),
        lerpByte(a.c.g, b.c.g, t),
        lerpByte(a.c.b, b.c.b, t),
        lerpByte(a.c.w, b.c.w, t),
      };
    }
  }
  return stops[n - 1].c;
}
