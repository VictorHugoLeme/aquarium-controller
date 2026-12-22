#pragma once
// Gradiente estático ao longo da luminária. Sem dependências do Arduino,
// para poder ser testado no host (pio test -e native).
#include <stdint.h>

struct ColorRGBW {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t w;
};

static const uint8_t GRADIENTE_MAX_STOPS = 8;
static const uint8_t GRADIENTE_MIN_STOPS = 2;

struct GradientStop {
  float p;      // posição física 0..1 (0 = esquerda, 1 = direita)
  ColorRGBW c;
};

// Ordena por posição e limita p a 0..1. Retorna a quantidade de paradas
// mantidas (no máximo GRADIENTE_MAX_STOPS).
uint8_t prepararGradiente(GradientStop* stops, uint8_t n);

// Cor RGBW na posição x (0..1). Exige paradas ordenadas (prepararGradiente).
// Antes da primeira / depois da última parada, mantém a cor da extremidade.
ColorRGBW corNoGradiente(const GradientStop* stops, uint8_t n, float x);
