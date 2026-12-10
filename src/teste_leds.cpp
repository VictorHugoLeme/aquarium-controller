

// #include <Arduino.h>
// #include <Adafruit_NeoPixel.h>
// #include <math.h>

// // =====================================================
// // HARDWARE
// // =====================================================

// #define PIN_LED 19
// #define NUM_LEDS 68

// // 30 seconds = 24 simulated hours
// // Use 60000UL for a 60-second cycle.
// #define DURACAO_CICLO_MS 30000UL

// Adafruit_NeoPixel fita(NUM_LEDS, PIN_LED, NEO_GRBW + NEO_KHZ800);

// float posicoesX[NUM_LEDS];
// uint8_t tabelaGama[256];

// struct ColorRGBW {
//   uint8_t r;
//   uint8_t g;
//   uint8_t b;
//   uint8_t w;
// };

// // =====================================================
// // PHYSICAL LED LAYOUT
// // =====================================================
// //
// // Viewed from above:
// //
// //                 LEFT                 RIGHT
// //
// // Strip 1:         21 ... 0
// // Strip 2:         22 ... 44
// // Strip 3:         67 ... 45
// //
// // Signal order:
// // Strip 1: RIGHT -> LEFT  (22 LEDs)
// // Strip 2: LEFT  -> RIGHT (23 LEDs)
// // Strip 3: RIGHT -> LEFT  (23 LEDs)
// //
// // Physical X:
// // LEFT  = 0.0
// // RIGHT = 1.0
// //

// float posicaoFisicaX(int indice) {
//   // Strip 1: indices 0-21, signal right -> left
//   if (indice < 22) {
//     return 1.0f - ((float)indice / 21.0f);
//   }

//   // Strip 2: indices 22-44, signal left -> right
//   if (indice < 45) {
//     int local = indice - 22;
//     return (float)local / 22.0f;
//   }

//   // Strip 3: indices 45-67, signal right -> left
//   int local = indice - 45;
//   return 1.0f - ((float)local / 22.0f);
// }

// void inicializarOtimizacoes() {
//   // Precalculate physical LED positions
//   for (int i = 0; i < NUM_LEDS; i++) {
//     posicoesX[i] = posicaoFisicaX(i);
//   }

//   // Precalculate gamma correction (2.2)
//   for (int i = 0; i < 256; i++) {
//     float norm = (float)i / 255.0f;
//     tabelaGama[i] = (uint8_t)roundf(powf(norm, 2.2f) * 255.0f);
//   }
// }

// // =====================================================
// // SUN DIRECTION
// // =====================================================

// enum DirecaoSolar {
//   ESQUERDA_PARA_DIREITA,
//   DIREITA_PARA_ESQUERDA
// };

// const DirecaoSolar DIRECAO_SOLAR = ESQUERDA_PARA_DIREITA;

// // =====================================================
// // PHOTOPERIOD CONFIGURATION (Minutes since midnight)
// // =====================================================

// const uint8_t MAX_BRILHO = 100;

// const uint16_t MIN_INICIO_PLATO = 540;  // 09:00
// const uint16_t MIN_FIM_PLATO = 1020;    // 17:00

// const uint16_t DURACAO_FADE_IN = 60;
// const uint16_t DURACAO_FADE_OUT = 90;

// // Spatial travel time across the aquarium
// const uint16_t DURACAO_DESLOCAMENTO_NASCER = 45;
// const uint16_t DURACAO_DESLOCAMENTO_POR = 60;

// const uint16_t MIN_FIM_NOTURNO = 1260;  // 21:00
// const uint8_t BRILHO_NOTURNO = 10; // Compensa a atenuação da gama 2.2 nos LEDs físicos

// const uint16_t DURACAO_APAGAR_NOTURNO = 20;

// // =====================================================
// // COLOR CONFIGURATION
// // =====================================================

// ColorRGBW cApagado = { 0, 0, 0, 0 };
// ColorRGBW cNoturno = { 0, 0, 255, 0 }; // Pure blue only (R=0, G=0, W=0)

// // =====================================================
// // COLOR INTERPOLATION & SMOOTHING
// // =====================================================

// ColorRGBW lerpColor(ColorRGBW a, ColorRGBW b, float t) {
//   t = constrain(t, 0.0f, 1.0f);

//   ColorRGBW res;
//   res.r = (uint8_t)roundf(a.r + ((float)b.r - a.r) * t);
//   res.g = (uint8_t)roundf(a.g + ((float)b.g - a.g) * t);
//   res.b = (uint8_t)roundf(a.b + ((float)b.b - a.b) * t);
//   res.w = (uint8_t)roundf(a.w + ((float)b.w - a.w) * t);

//   return res;
// }

// float smoothstep(float t) {
//   t = constrain(t, 0.0f, 1.0f);
//   return t * t * (3.0f - 2.0f * t);
// }

// uint8_t aplicarGama(float valor0a255) {
//   if (valor0a255 <= 0.5f) return 0;
//   int indice = (int)roundf(constrain(valor0a255, 0.0f, 255.0f));
//   uint8_t g = tabelaGama[indice];
//   return (g == 0) ? 1 : g;
// }

// // =====================================================
// // COLOR TEMPERATURE (2000K -> 6500K)
// // =====================================================

// ColorRGBW corPorTemperatura(float tempNorm) {
//   tempNorm = constrain(tempNorm, 0.0f, 1.0f);
//   ColorRGBW c;

//   if (tempNorm < 0.25f) {
//     // Pure deep red-orange start (prevents green tint at low PWM)
//     c.r = 255;
//     c.g = 0;
//     c.b = 0;
//     c.w = 0;
//   } else if (tempNorm < 0.55f) {
//     // Deep red -> warm golden amber (3200K)
//     float k = (tempNorm - 0.25f) / 0.30f;
//     c.r = 255;
//     c.g = (uint8_t)roundf(k * 110.0f);
//     c.b = 0;
//     c.w = (uint8_t)roundf(k * 35.0f);
//   } else {
//     // Warm golden (3200K) -> natural daylight (6500K)
//     float k = (tempNorm - 0.55f) / 0.45f;
//     c.r = (uint8_t)roundf(255.0f - k * 45.0f);
//     c.g = (uint8_t)roundf(110.0f + k * 125.0f);
//     c.b = (uint8_t)roundf(k * 255.0f);
//     c.w = (uint8_t)roundf(35.0f + k * 220.0f);
//   }

//   return c;
// }

// // =====================================================
// // DIRECTIONAL TRAVEL OFFSET
// // =====================================================

// float calcularAtrasoDirecional(
//   float x,
//   DirecaoSolar direcao,
//   uint16_t duracao
// ) {
//   float progresso = (direcao == ESQUERDA_PARA_DIREITA) ? x : (1.0f - x);
//   return progresso * duracao;
// }

// // =====================================================
// // PER-LED SOLAR CALCULATION
// // =====================================================

// void calcularLuzPixel(
//   uint16_t minAtual,
//   float x,
//   ColorRGBW &corAlvo,
//   float &brilhoAlvo
// ) {
//   corAlvo = cApagado;
//   brilhoAlvo = 0.0f;

//   int32_t inicioNascer =
//     (int32_t)MIN_INICIO_PLATO -
//     (int32_t)DURACAO_FADE_IN -
//     (int32_t)DURACAO_DESLOCAMENTO_NASCER;

//   float atrasoNascer = calcularAtrasoDirecional(
//     x,
//     DIRECAO_SOLAR,
//     DURACAO_DESLOCAMENTO_NASCER
//   );
//   float inicioLocalNascer = inicioNascer + atrasoNascer;

//   float atrasoPor = calcularAtrasoDirecional(
//     x,
//     DIRECAO_SOLAR,
//     DURACAO_DESLOCAMENTO_POR
//   );
//   float inicioLocalPor = MIN_FIM_PLATO + atrasoPor;

//   // ---------------------------------------------------
//   // 1. MOONLIGHT SHUTDOWN: starts at 21:00
//   // ---------------------------------------------------
//   if (minAtual >= MIN_FIM_NOTURNO) {
//     float pOff =
//       (float)(minAtual - MIN_FIM_NOTURNO) /
//       (float)max((uint16_t)1, DURACAO_APAGAR_NOTURNO);

//     pOff = constrain(pOff, 0.0f, 1.0f);

//     if (pOff >= 1.0f) {
//       corAlvo = cApagado;
//       brilhoAlvo = 0.0f;
//       return;
//     }

//     brilhoAlvo = BRILHO_NOTURNO * (1.0f - smoothstep(pOff));
//     corAlvo = (brilhoAlvo <= 0.01f) ? cApagado : cNoturno;
//     return;
//   }

//   // ---------------------------------------------------
//   // 2. SUNRISE
//   // ---------------------------------------------------
//   if (minAtual < MIN_INICIO_PLATO) {
//     if (minAtual < inicioLocalNascer) {
//       corAlvo = cApagado;
//       brilhoAlvo = 0.0f;
//       return;
//     }

//     float p =
//       ((float)minAtual - inicioLocalNascer) /
//       (float)DURACAO_FADE_IN;

//     float curva = smoothstep(p);
//     corAlvo = corPorTemperatura(curva);
//     brilhoAlvo = curva * MAX_BRILHO;
//     return;
//   }

//   // ---------------------------------------------------
//   // 3. DAYLIGHT PLATEAU
//   // ---------------------------------------------------
//   if (minAtual < MIN_FIM_PLATO) {
//     corAlvo = corPorTemperatura(1.0f);
//     brilhoAlvo = MAX_BRILHO;
//     return;
//   }

//   // ---------------------------------------------------
//   // 4. SUNSET (DIRECT AMBER -> MOONLIGHT TRANSITION)
//   // ---------------------------------------------------
//   if (minAtual < inicioLocalPor) {
//     corAlvo = corPorTemperatura(1.0f);
//     brilhoAlvo = MAX_BRILHO;
//     return;
//   }

//   float p =
//     ((float)minAtual - inicioLocalPor) /
//     (float)DURACAO_FADE_OUT;

//   p = constrain(p, 0.0f, 1.0f);

//   // ---> SUBSTITUA DAQUI PARA BAIXO (dentro de calcularLuzPixel) <---

//   // Queda de brilho acelerada no início para já estar baixa (~15%) quando o azul entrar
//   float quedaBrilho = 1.0f - powf(1.0f - p, 1.8f);

//   brilhoAlvo = MAX_BRILHO -
//     quedaBrilho * (MAX_BRILHO - BRILHO_NOTURNO);

//   // 0% -> 75%: esfria do branco solar até o vermelho-âmbar profundo
//   // 75% -> 100%: mistura suavemente com o azul lunar já em baixa intensidade
//   if (p < 0.75f) {
//     float tempK = 1.0f - (p / 0.75f);
//     corAlvo = corPorTemperatura(tempK);
//   } else {
//     float k = (p - 0.75f) / 0.25f;
//     corAlvo = lerpColor(
//       corPorTemperatura(0.0f),
//       cNoturno,
//       smoothstep(k)
//     );
//   }

//   // ---> ATÉ AQUI <---

//   // Once sunset finishes, hold moonlight until 21:00
//   if (p >= 1.0f) {
//     corAlvo = cNoturno;
//     brilhoAlvo = BRILHO_NOTURNO;
//   }
// }

// // =====================================================
// // GLOBAL PHASE LABEL
// // =====================================================

// const char* obterFase(uint16_t minAtual) {
//   uint16_t fimPor =
//     MIN_FIM_PLATO +
//     DURACAO_DESLOCAMENTO_POR +
//     DURACAO_FADE_OUT;

//   uint16_t fimApagar =
//     MIN_FIM_NOTURNO +
//     DURACAO_APAGAR_NOTURNO;

//   if (minAtual < MIN_INICIO_PLATO) {
//     return "Nascer do Sol";
//   }

//   if (minAtual < MIN_FIM_PLATO) {
//     return "Plato Solar";
//   }

//   if (minAtual < fimPor) {
//     return "Por do Sol";
//   }

//   if (minAtual < MIN_FIM_NOTURNO) {
//     return "Luz Lunar";
//   }

//   if (minAtual < fimApagar) {
//     return "Apagando";
//   }

//   return "Repouso Noturno";
// }

// // =====================================================
// // SETUP
// // =====================================================

// void setup() {
//   Serial.begin(115200);
//   delay(500);

//   inicializarOtimizacoes();

//   fita.begin();
//   fita.clear();
//   fita.show();
// }

// // =====================================================
// // MAIN LOOP
// // =====================================================

// unsigned long ultimoLog = 0;

// void loop() {
//   unsigned long tempoNoCiclo =
//     millis() % DURACAO_CICLO_MS;

//   uint16_t minutoSimulado =
//     (tempoNoCiclo * 1440UL) / DURACAO_CICLO_MS;

//   float brilhoCentro = 0.0f;
//   ColorRGBW corCentro = cApagado;

//   for (int i = 0; i < NUM_LEDS; i++) {
//     float x = posicoesX[i];

//     ColorRGBW cor;
//     float brilhoPct;

//     calcularLuzPixel(
//       minutoSimulado,
//       x,
//       cor,
//       brilhoPct
//     );

//     // Minimum floor set to 0.0f so moonlight stays at 5% and off stays 0%
//     float fator = constrain(
//       brilhoPct / 100.0f,
//       0.0f,
//       1.0f
//     );

//     uint8_t rOut = aplicarGama(cor.r * fator);
//     uint8_t gOut = aplicarGama(cor.g * fator);
//     uint8_t bOut = aplicarGama(cor.b * fator);
//     uint8_t wOut = aplicarGama(cor.w * fator);

//     fita.setPixelColor(
//       i,
//       fita.Color(rOut, gOut, bOut, wOut)
//     );

//     if (i == 33) {
//       corCentro = cor;
//       brilhoCentro = brilhoPct;
//     }
//   }

//   fita.show();

//   if (millis() - ultimoLog >= 1000) {
//     ultimoLog = millis();

//     uint8_t hora = minutoSimulado / 60;
//     uint8_t min = minutoSimulado % 60;

//     Serial.printf(
//       "[%02d:%02d] %-22s | Centro: %3.0f%% | RGBW(%3d,%3d,%3d,%3d)\n",
//       hora,
//       min,
//       obterFase(minutoSimulado),
//       brilhoCentro,
//       corCentro.r,
//       corCentro.g,
//       corCentro.b,
//       corCentro.w
//     );
//   }

//   delay(20);
// }