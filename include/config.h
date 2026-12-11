#pragma once
#include <Arduino.h>

// =========================================================================
// MAPA DE PINOS VALIDADO (ESP32 DevKit 38 Pinos)
// =========================================================================
#define PIN_REL_AQUECEDOR 14
#define PIN_SW_AQUECEDOR  13

#define PIN_REL_FILTRO    32
#define PIN_SW_FILTRO     21

#define PIN_REL_CO2       33
#define PIN_SW_CO2        25

#define PIN_REL_CHILLER   26
#define PIN_SW_CHILLER    27

#define I2C_SDA           16
#define I2C_SCL           18

#define PIN_BOTAO_EXT     4
#define PIN_LED_SK6812    19
#define NUM_LEDS          68
#define PIN_DS18B20       23

#define USAR_DISPLAY_LCD  0

#define MODO_DEMO_RAPIDO   0
#define DEMO_DURACAO_MS    60000UL

// =========================================================================
// MODOS E CENAS DE ILUMINAÇÃO
// =========================================================================
enum ModoIluminacao : uint8_t {
  LUZ_CIRCADIANO = 0,
  LUZ_MANUAL_FULL = 1,
  LUZ_CENA_SPOT = 2,
  LUZ_CENA_NUVENS = 3,
  LUZ_CENA_MANUTENCAO = 4,
  LUZ_CENA_TEMPESTADE = 5
};

enum DirecaoSolar : uint8_t {
  ESQUERDA_PARA_DIREITA = 0,
  DIREITA_PARA_ESQUERDA = 1
};

struct ColorRGBW {
  uint8_t r;
  uint8_t g;
  uint8_t b;
  uint8_t w;
};

struct ManualSceneConfig {
  uint8_t brilho = 70;
  ColorRGBW cor = {226, 232, 240, 128}; // #e2e8f080
};

struct SpotSceneConfig {
  float centroX = 0.50f;
  float largura = 0.22f;
  uint8_t brilhoSpot = 85;
  uint8_t brilhoFundo = 5;
  ColorRGBW corSpot = {226, 232, 240, 128}; // #e2e8f080
  ColorRGBW corFundo = {0, 0, 255, 0};
};

// =========================================================================
// CONFIGURAÇÃO DE FOTOPERÍODO E CLIMA (Sincronizada com Blynk V2 e NVS)
// corPlato: #RRGGBBAA, sendo AA o canal W (branco), não transparência.
// Também aceita o formato legado #RRGGBB, interpretando W como zero.
// =========================================================================
struct PhotoperiodConfig {
  bool autoLuz = true;
  bool nuvensAuto = true;
  int maxBrilho = 100;
  char corPlato[10] = "#e2e8f000";
  int minInicioPlato = 9 * 60;
  int minFimPlato = 17 * 60;
  int duracaoFadeIn = 60;
  int duracaoFadeOut = 90;
  int minFimNoturno = 21 * 60;
  int brilhoNoturno = 10;
  bool co2Auto = true;
  int co2AntecipacaoMin = 60;
  int co2DesligarAntesMin = 45;
  float tempAlvo = 25.5f;
  float histerese = 0.4f;
};

// =========================================================================
// ESTADO GLOBAL EM TEMPO REAL
// =========================================================================
struct SystemState {
  float tempAtual = 25.4f;
  int brilhoAtual = 0;
  bool luzLigada = true;

  bool estadoFiltro = true;
  bool estadoCo2 = false;
  bool estadoAquecedor = false;
  bool estadoChiller = false;

  int overrideFiltro = 0;
  int overrideCo2 = 0;
  int overrideAquecedor = 0;
  int overrideChiller = 0;

  bool swAquecedorAuto = true;
  bool swFiltroAuto = true;
  bool swCo2Auto = true;
  bool swChillerAuto = true;

  bool feedModeActive = false;
  unsigned long feedModeStart = 0;
};