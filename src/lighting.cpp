#include "lighting.h"
#include <Adafruit_NeoPixel.h>
#include <math.h>
#include <string.h>

static Adafruit_NeoPixel strip(NUM_LEDS, PIN_LED_SK6812, NEO_GRBW + NEO_KHZ800);

static const ColorRGBW C_APAGADO = {0, 0, 0, 0};
static const ColorRGBW C_NOTURNO = {0, 0, 255, 0};

static const uint16_t DURACAO_DESLOCAMENTO_NASCER = 45;
static const uint16_t DURACAO_DESLOCAMENTO_POR = 60;

static const uint16_t DURACAO_APAGAR_NOTURNO = 20;

// ============================================================
// CONFIGURACAO DAS NUVENS
// Medidas fisicas em centimetros, considerando a luminaria com 40 cm.
// A largura informada e a largura TOTAL da nuvem, nao o raio.
// Ex.: 20 cm = metade do comprimento da luminaria.
// ============================================================

#ifndef MODO_DEMO_RAPIDO
  #define MODO_DEMO_RAPIDO 0
#endif

static const float LUMINARIA_COMPRIMENTO_CM = 40.0f;

#if MODO_DEMO_RAPIDO
  static const float NUVENS_CICLO_SEGUNDOS = 18.0f;
#else
  static const float NUVENS_CICLO_SEGUNDOS = 25.0f;
#endif

// Atenuacao maxima: 0.95 = pode retirar ate 95% do brilho.
static const float NUVENS_ATENUACAO_DIA = 0.90f;
static const float NUVENS_ATENUACAO_NOITE = 0.25f;

// Contraste: valores menores deixam as sombras mais fortes e espalhadas.
static const float NUVENS_EXPOENTE_SOMBRA = 0.35f;

// Irregularidade das bordas e variacao lenta da densidade.
static const float NUVENS_IRREGULARIDADE_1 = 0.085f;
static const float NUVENS_IRREGULARIDADE_2 = 0.045f;
static const float NUVENS_VARIACAO_DENSIDADE = 0.12f;

// Intensidade da mudanca de tom causada pelas nuvens durante o dia.
static const float NUVENS_TOM_DIFUSO = 0.45f;


// Cada nuvem e configurada individualmente neste array.
// larguraCm: largura TOTAL da nuvem em centimetros.
// distanciaInicialCm: distancia inicial ao longo do percurso, em centimetros.
// densidade: intensidade propria da sombra (0.0 a 1.0).
// velocidade: multiplicador da velocidade base (1.0 = normal).
struct Nuvem {
  float larguraCm;
  float densidade;
  float velocidade;
  float detalhe;
  float distanciaInicialCm;
};

static const Nuvem nuvens[] = {
  // largura, densidade, velocidade, detalhe, distancia inicial
  { 20.0f, 0.96f, 1.44f, 1.7f,  0.0f },
  { 10.0f, 0.78f, 1.44f, 4.9f, 22.0f }
};

float LightingEngine::posicaoFisicaX(int indice) {
  if (indice < 22) return 1.0f - ((float)indice / 21.0f);
  if (indice < 45) return (float)(indice - 22) / 22.0f;
  return 1.0f - ((float)(indice - 45) / 22.0f);
}

void LightingEngine::begin() {
  for (int i = 0; i < NUM_LEDS; i++) {
    _posicoesX[i] = posicaoFisicaX(i);
  }
  for (int i = 0; i < 256; i++) {
    float norm = (float)i / 255.0f;
    _tabelaGama[i] = (uint8_t)roundf(powf(norm, 2.2f) * 255.0f);
  }
  strip.begin();
  strip.clear();
  strip.show();
}

void LightingEngine::setModo(ModoIluminacao novoModo) {
  _modo = novoModo;
}

void LightingEngine::ativarCenaSpot(float centroX, float largura, uint8_t brilhoSpot, uint8_t brilhoFundo) {
  _spotCfg.centroX = constrain(centroX, 0.0f, 1.0f);
  _spotCfg.largura = constrain(largura, 0.05f, 0.50f);
  _spotCfg.brilhoSpot = constrain(brilhoSpot, 0, 100);
  _spotCfg.brilhoFundo = constrain(brilhoFundo, 0, 100);
  _modo = LUZ_CENA_SPOT;
}

bool LightingEngine::ativarCenaPorNome(const char* nome) {
  if (!nome) return false;
  if (strcmp(nome, "circadiano") == 0) { _modo = LUZ_CIRCADIANO; return true; }
  if (strcmp(nome, "spot") == 0)       { _modo = LUZ_CENA_SPOT; return true; }
  if (strcmp(nome, "nuvens") == 0)     { _modo = LUZ_CENA_NUVENS; return true; }
  if (strcmp(nome, "manutencao") == 0) { _modo = LUZ_CENA_MANUTENCAO; return true; }
  if (strcmp(nome, "tempestade") == 0) { _modo = LUZ_CENA_TEMPESTADE; return true; }
  return false;
}

uint8_t LightingEngine::aplicarGama(float valor0a255) {
  if (valor0a255 <= 0.5f) return 0;
  int indice = (int)roundf(constrain(valor0a255, 0.0f, 255.0f));
  uint8_t g = _tabelaGama[indice];
  return (g == 0) ? 1 : g;
}

float LightingEngine::smoothstep(float t) {
  t = constrain(t, 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}

ColorRGBW LightingEngine::lerpColor(ColorRGBW a, ColorRGBW b, float t) {
  t = constrain(t, 0.0f, 1.0f);
  return {
    (uint8_t)roundf(a.r + ((float)b.r - a.r) * t),
    (uint8_t)roundf(a.g + ((float)b.g - a.g) * t),
    (uint8_t)roundf(a.b + ((float)b.b - a.b) * t),
    (uint8_t)roundf(a.w + ((float)b.w - a.w) * t)
  };
}

ColorRGBW LightingEngine::corPorTemperatura(float tempNorm) {
  tempNorm = constrain(tempNorm, 0.0f, 1.0f);
  ColorRGBW c;

  if (tempNorm < 0.25f) {
    c = {255, 0, 0, 0};
  } else if (tempNorm < 0.55f) {
    float k = (tempNorm - 0.25f) / 0.30f;
    c.r = 255;
    c.g = (uint8_t)roundf(k * 110.0f);
    c.b = 0;
    c.w = (uint8_t)roundf(k * 35.0f);
  } else {
    float k = (tempNorm - 0.55f) / 0.45f;
    c.r = (uint8_t)roundf(255.0f - k * 45.0f);
    c.g = (uint8_t)roundf(110.0f + k * 125.0f);
    c.b = (uint8_t)roundf(k * 255.0f);
    c.w = (uint8_t)roundf(35.0f + k * 220.0f);
  }
  return c;
}

static uint8_t hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return 0;
}

static bool ehHexadecimal(char c) {
  return (c >= '0' && c <= '9') ||
         (c >= 'a' && c <= 'f') ||
         (c >= 'A' && c <= 'F');
}

static ColorRGBW parseCorPlatoRGBW(const char* hex) {
  // Padrao: RGB neutro, sem componente branco adicional.
  uint8_t r = 0xe2, g = 0xe8, b = 0xf0, w = 0;

  if (!hex || hex[0] != '#') return {r, g, b, w};

  const size_t tamanho = strlen(hex);
  const bool formatoRGB = (tamanho == 7);   // #RRGGBB legado
  const bool formatoRGBW = (tamanho == 9);  // #RRGGBBAA (AA representa W)

  if (!formatoRGB && !formatoRGBW) return {r, g, b, w};

  for (size_t i = 1; i < tamanho; i++) {
    if (!ehHexadecimal(hex[i])) return {r, g, b, w};
  }

  r = (hexNibble(hex[1]) << 4) | hexNibble(hex[2]);
  g = (hexNibble(hex[3]) << 4) | hexNibble(hex[4]);
  b = (hexNibble(hex[5]) << 4) | hexNibble(hex[6]);

  // Em cores antigas (#RRGGBB), W permanece em zero.
  // No formato novo, os dois ultimos digitos sao o canal branco W.
  if (formatoRGBW) {
    w = (hexNibble(hex[7]) << 4) | hexNibble(hex[8]);
  }

  return {r, g, b, w};
}

float LightingEngine::calcularAtrasoDirecional(float x, uint16_t duracao) {
  float progresso = (_direcao == ESQUERDA_PARA_DIREITA) ? x : (1.0f - x);
  return progresso * (float)duracao;
}

void LightingEngine::aplicarModuladorNuvens(
  float x, float minAtual, const PhotoperiodConfig& cfg,
  ColorRGBW& cor, float& brilho
) {
  if (!cfg.nuvensAuto || brilho <= 0.5f) return;

  const float cicloNuvemSeg = NUVENS_CICLO_SEGUNDOS;
  const float tempoSeg = (float)millis() * 0.001f;

  // O efeito atua em todas as fases com luz: nascer, plato, po e luar.
  // A noite recebe sombra mais discreta para preservar a leitura do luar.
  const float fimPor =
    (float)(cfg.minFimPlato +
            cfg.duracaoFadeOut +
            DURACAO_DESLOCAMENTO_POR);

  const bool ehNoite = (minAtual >= fimPor);
  const float atenuacaoMax = ehNoite ? NUVENS_ATENUACAO_NOITE : NUVENS_ATENUACAO_DIA;

  const int totalNuvens = sizeof(nuvens) / sizeof(nuvens[0]);

  // Converte a largura total em raio normalizado.
  // 20 cm numa luminaria de 40 cm resulta em raio 0.25 (largura total 0.50).
  float maiorRaioCm = 0.0f;
  for (int i = 0; i < totalNuvens; i++) {
    const float raioCm = constrain(
      nuvens[i].larguraCm * 0.5f,
      0.1f,
      LUMINARIA_COMPRIMENTO_CM
    );
    if (raioCm > maiorRaioCm) maiorRaioCm = raioCm;
  }

  // O percurso inclui uma margem de meia largura em cada extremidade,
  // para a nuvem entrar e sair suavemente sem saltar sobre os LEDs.
  const float percursoCm = LUMINARIA_COMPRIMENTO_CM + (2.0f * maiorRaioCm);

  float sombraTotal = 0.0f;

  for (int i = 0; i < totalNuvens; i++) {
    const Nuvem& n = nuvens[i];

    const float raioCm = constrain(
      n.larguraCm * 0.5f,
      0.1f,
      LUMINARIA_COMPRIMENTO_CM
    );
    const float raioNorm = raioCm / LUMINARIA_COMPRIMENTO_CM;

    // Cada nuvem percorre o mesmo caminho, com velocidade e deslocamento
    // inicial proprios. A distancia inicial e informada em centimetros.
    const float deslocamentoCm = fmodf(
      (tempoSeg * n.velocidade / cicloNuvemSeg) * percursoCm +
      n.distanciaInicialCm,
      percursoCm
    );
    const float centroCm = -maiorRaioCm + deslocamentoCm;
    const float centro = centroCm / LUMINARIA_COMPRIMENTO_CM;

    // Bordas assimetricas e onduladas.
    const float ondulacao =
      NUVENS_IRREGULARIDADE_1 * sinf((x * 16.0f) + n.detalhe) +
      NUVENS_IRREGULARIDADE_2 * sinf(
        (x * 29.0f) - (tempoSeg * 0.025f) + (n.detalhe * 1.9f)
      );

    float distNorm = (fabsf(x - centro) / raioNorm) + ondulacao;
    if (distNorm >= 1.0f) continue;

    distNorm = constrain(distNorm, 0.0f, 1.0f);

    const float borda = 1.0f - smoothstep(distNorm);
    const float nucleo =
      0.82f + 0.18f * (1.0f - smoothstep(distNorm * 0.72f));

    const float variacao =
      (1.0f - NUVENS_VARIACAO_DENSIDADE) +
      NUVENS_VARIACAO_DENSIDADE *
        (0.5f + 0.5f * sinf((tempoSeg * 0.11f) + n.detalhe));

    const float sombraNuvem = constrain(
      borda * nucleo * n.densidade * variacao,
      0.0f,
      0.96f
    );

    // Sobreposicao de sombras sem soma linear excessiva.
    sombraTotal =
      1.0f - (1.0f - sombraTotal) * (1.0f - sombraNuvem);
  }

  sombraTotal = constrain(sombraTotal, 0.0f, 1.0f);
  sombraTotal = powf(sombraTotal, NUVENS_EXPOENTE_SOMBRA);

  // Atenuacao suficientemente forte para ser perceptivel no teste,
  // mas sem apagar LEDs nem interromper o fotoperiodo.
  brilho *= (1.0f - sombraTotal * atenuacaoMax);

  // Nuvens diurnas tornam a luz um pouco mais difusa/fria.
  // No luar, mantemos a cor azul original e variamos apenas o brilho.
  if (!ehNoite && sombraTotal > 0.001f) {
    const ColorRGBW tomDifuso = {
      (uint8_t)roundf((float)cor.r * 0.92f),
      (uint8_t)roundf((float)cor.g * 0.96f),
      (uint8_t)roundf((float)cor.b * 1.00f),
      (uint8_t)roundf((float)cor.w * 0.88f)
    };

    cor = lerpColor(cor, tomDifuso, sombraTotal * NUVENS_TOM_DIFUSO);
  }
}

void LightingEngine::calcularPixelCircadiano(
  float minAtual, float x, const PhotoperiodConfig& cfg,
  ColorRGBW& corAlvo, float& brilhoAlvo
) {
  corAlvo = C_APAGADO;
  brilhoAlvo = 0.0f;

  float inicioNascer = (float)cfg.minInicioPlato - (float)cfg.duracaoFadeIn - (float)DURACAO_DESLOCAMENTO_NASCER;
  float inicioLocalNascer = inicioNascer + calcularAtrasoDirecional(x, DURACAO_DESLOCAMENTO_NASCER);
  float inicioLocalPor = (float)cfg.minFimPlato + calcularAtrasoDirecional(x, DURACAO_DESLOCAMENTO_POR);

  if (minAtual >= (float)cfg.minFimNoturno) {
    float pOff = constrain((minAtual - (float)cfg.minFimNoturno) / (float)DURACAO_APAGAR_NOTURNO, 0.0f, 1.0f);
    if (pOff >= 1.0f) return;

    brilhoAlvo = cfg.brilhoNoturno * (1.0f - smoothstep(pOff));
    corAlvo = (brilhoAlvo <= 0.01f) ? C_APAGADO : C_NOTURNO;
    aplicarModuladorNuvens(x, minAtual, cfg, corAlvo, brilhoAlvo);
    return;
  }

  if (minAtual < (float)cfg.minInicioPlato) {
    if (minAtual < inicioLocalNascer) return;
    float p = (minAtual - inicioLocalNascer) / (float)max(1, cfg.duracaoFadeIn);
    float curva = smoothstep(p);
    corAlvo = lerpColor(corPorTemperatura(0.0f), parseCorPlatoRGBW(cfg.corPlato), curva);
    brilhoAlvo = curva * cfg.maxBrilho;
    aplicarModuladorNuvens(x, minAtual, cfg, corAlvo, brilhoAlvo);
    return;
  }

  if (minAtual < (float)cfg.minFimPlato || minAtual < inicioLocalPor) {
    corAlvo = parseCorPlatoRGBW(cfg.corPlato);
    brilhoAlvo = cfg.maxBrilho;
    aplicarModuladorNuvens(x, minAtual, cfg, corAlvo, brilhoAlvo);
    return;
  }

  float p = constrain((minAtual - inicioLocalPor) / (float)max(1, cfg.duracaoFadeOut), 0.0f, 1.0f);
  float quedaBrilho = 1.0f - powf(1.0f - p, 1.8f);
  brilhoAlvo = cfg.maxBrilho - quedaBrilho * (cfg.maxBrilho - cfg.brilhoNoturno);

  if (p < 0.75f) {
    // Comeca exatamente na cor do plato, sem salto para branco frio.
    // Em seguida aquece gradualmente ate o vermelho do por-do-sol.
    const ColorRGBW corPlato = parseCorPlatoRGBW(cfg.corPlato);
    const float progressoCor = smoothstep(p / 0.75f);
    corAlvo = lerpColor(
      corPlato,
      corPorTemperatura(0.0f),
      progressoCor
    );
  } else {
    // Transicao final do vermelho para o azul noturno.
    const float k = (p - 0.75f) / 0.25f;
    corAlvo = lerpColor(
      corPorTemperatura(0.0f),
      C_NOTURNO,
      smoothstep(k)
    );
  }

  if (p >= 1.0f) {
    corAlvo = C_NOTURNO;
    brilhoAlvo = cfg.brilhoNoturno;
  }

  aplicarModuladorNuvens(x, minAtual, cfg, corAlvo, brilhoAlvo);
}

void LightingEngine::calcularPixelSpot(float x, ColorRGBW& corAlvo, float& brilhoAlvo) {
  float dist = fabsf(x - _spotCfg.centroX);
  if (dist >= _spotCfg.largura) {
    corAlvo = _spotCfg.corFundo;
    brilhoAlvo = (float)_spotCfg.brilhoFundo;
    return;
  }

  float t = 1.0f - (dist / _spotCfg.largura);
  float intensidade = smoothstep(t);

  corAlvo = lerpColor(_spotCfg.corFundo, _spotCfg.corSpot, intensidade);
  brilhoAlvo = _spotCfg.brilhoFundo + intensidade * ((float)_spotCfg.brilhoSpot - (float)_spotCfg.brilhoFundo);
}

void LightingEngine::calcularPixelNuvens(float x, const PhotoperiodConfig& cfg, ColorRGBW& corAlvo, float& brilhoAlvo) {
  float t = (float)millis() * 0.00035f;
  float onda1 = sinf((x * 5.5f) - t);
  float onda2 = sinf((x * 11.0f) - (t * 1.6f));
  float fatorNuvem = constrain(0.75f + 0.18f * onda1 + 0.07f * onda2, 0.35f, 1.0f);

  ColorRGBW sol = corPorTemperatura(0.92f);
  ColorRGBW sombra = {140, 175, 230, 140};

  corAlvo = lerpColor(sombra, sol, (fatorNuvem - 0.35f) / 0.65f);
  brilhoAlvo = cfg.maxBrilho * fatorNuvem;
}

void LightingEngine::calcularPixelManutencao(ColorRGBW& corAlvo, float& brilhoAlvo) {
  corAlvo = {220, 230, 240, 255};
  brilhoAlvo = 85.0f;
}

void LightingEngine::calcularPixelTempestade(float x, ColorRGBW& corAlvo, float& brilhoAlvo) {
  ColorRGBW ceuNublado = {25, 45, 110, 15};
  float baseBrilho = 22.0f;

  float dist = fabsf(x - _raioCentroX);
  if (_raioIntensidade > 0 && dist < 0.25f) {
    float foco = smoothstep(1.0f - (dist / 0.25f));
    float pulso = ((float)_raioIntensidade / 255.0f) * foco;
    ColorRGBW flash = {230, 240, 255, 255};
    corAlvo = lerpColor(ceuNublado, flash, pulso);
    brilhoAlvo = baseBrilho + pulso * (100.0f - baseBrilho);
  } else {
    corAlvo = ceuNublado;
    brilhoAlvo = baseBrilho;
  }
}

int LightingEngine::update(float minuteOfDay, const PhotoperiodConfig& cfg, bool luzManualLigada) {
  if (_modo == LUZ_CENA_TEMPESTADE) {
    unsigned long now = millis();
    if (now - _ultimoRaioMs >= _proximoRaioIntervalo) {
      _ultimoRaioMs = now;
      _proximoRaioIntervalo = random(3500, 9500);
      _raioCentroX = (float)random(10, 90) / 100.0f;
      _raioIntensidade = 255;
    } else if (_raioIntensidade > 0) {
      _raioIntensidade = (_raioIntensidade > 25) ? (_raioIntensidade - 25) : 0;
    }
  }

  float somaBrilho = 0.0f;

  for (int i = 0; i < NUM_LEDS; i++) {
    ColorRGBW cor = C_APAGADO;
    float brilhoPct = 0.0f;

    switch (_modo) {
      case LUZ_CIRCADIANO:
        calcularPixelCircadiano(minuteOfDay, _posicoesX[i], cfg, cor, brilhoPct);
        break;
      case LUZ_MANUAL_FULL:
        cor = parseCorPlatoRGBW(cfg.corPlato);
        brilhoPct = luzManualLigada ? (float)cfg.maxBrilho : 0.0f;
        break;
      case LUZ_CENA_SPOT:
        calcularPixelSpot(_posicoesX[i], cor, brilhoPct);
        break;
      case LUZ_CENA_NUVENS:
        calcularPixelNuvens(_posicoesX[i], cfg, cor, brilhoPct);
        break;
      case LUZ_CENA_MANUTENCAO:
        calcularPixelManutencao(cor, brilhoPct);
        break;
      case LUZ_CENA_TEMPESTADE:
        calcularPixelTempestade(_posicoesX[i], cor, brilhoPct);
        break;
    }

    somaBrilho += brilhoPct;

    float fator = constrain(brilhoPct / 100.0f, 0.0f, 1.0f);
    strip.setPixelColor(
      i,
      strip.Color(
        aplicarGama(cor.r * fator),
        aplicarGama(cor.g * fator),
        aplicarGama(cor.b * fator),
        aplicarGama(cor.w * fator)
      )
    );
  }

  strip.show();
  return (int)roundf(somaBrilho / (float)NUM_LEDS);
}