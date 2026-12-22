#pragma once
#include <Arduino.h>
#include "gradient.h"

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

// Demo rápida do ciclo circadiano (ligada pela UI via comando "set_demo").
// Acelera SÓ a iluminação: 24 h simuladas em DEMO_DURACAO_MS. CO2 e termostato
// continuam no relógio real. Desliga sozinha após DEMO_TIMEOUT_MS.
#define DEMO_DURACAO_MS    60000UL
#define DEMO_TIMEOUT_MS    (10UL * 60UL * 1000UL)
// Cada ciclo da demo começa este tanto de minutos antes do início do nascer do sol
#define DEMO_ANTECEDENCIA_MIN 30

// =========================================================================
// MODOS E CENAS DE ILUMINAÇÃO
// =========================================================================
enum ModoIluminacao : uint8_t {
  LUZ_CIRCADIANO = 0,
  LUZ_MANUAL_FULL = 1,
  LUZ_CENA_SPOT = 2,
  LUZ_CENA_NUVENS = 3,
  LUZ_CENA_MANUTENCAO = 4,
  LUZ_CENA_TEMPESTADE = 5,
  LUZ_CENA_GRADIENTE = 6
};

enum DirecaoSolar : uint8_t {
  ESQUERDA_PARA_DIREITA = 0,
  DIREITA_PARA_ESQUERDA = 1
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

struct GradientSceneConfig {
  GradientStop stops[GRADIENTE_MAX_STOPS];
  uint8_t n = 0;          // 0 = nenhum gradiente recebido desde o boot
  uint8_t brilho = 80;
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
// OVERRIDES MANUAIS (comandos da UI)
// =========================================================================
enum Override : uint8_t {
  OVR_AUTO = 0,  // segue a automacao
  OVR_ON   = 1,  // forcado ligado
  OVR_OFF  = 2   // forcado desligado
};

// Overrides manuais expiram sozinhos e voltam para AUTO depois deste tempo,
// para que um comando esquecido nao deixe aquecedor/CO2/filtro travado.
static const unsigned long OVERRIDE_TIMEOUT_MS = 4UL * 60UL * 60UL * 1000UL; // 4 h

// Seguranca do aquecedor: desliga sempre (mesmo com override ON) acima de
// tempAlvo + MARGEM_CORTE_AQUECEDOR, ou se o sensor falhar por FALHAS_SENSOR_MAX leituras.
static const float MARGEM_CORTE_AQUECEDOR = 1.5f;
static const uint8_t FALHAS_SENSOR_MAX = 5;

// =========================================================================
// ESTADO GLOBAL EM TEMPO REAL
// =========================================================================
struct SystemState {
  float tempAtual = 0.0f;
  int brilhoAtual = 0;
  bool luzLigada = true;

  bool estadoFiltro = true;
  bool estadoCo2 = false;
  bool estadoAquecedor = false;
  bool estadoChiller = false;

  Override overrideFiltro = OVR_AUTO;
  Override overrideCo2 = OVR_AUTO;
  Override overrideAquecedor = OVR_AUTO;
  Override overrideChiller = OVR_AUTO;

  unsigned long overrideFiltroMs = 0;
  unsigned long overrideCo2Ms = 0;
  unsigned long overrideAquecedorMs = 0;
  unsigned long overrideChillerMs = 0;

  bool sensorOk = false;   // so fica true apos a primeira leitura valida

  uint8_t falhasSensor = 0;

  bool swAquecedorAuto = true;
  bool swFiltroAuto = true;
  bool swCo2Auto = true;
  bool swChillerAuto = true;

  bool demoAtivo = false;
  unsigned long demoInicioMs = 0;

  bool feedModeActive = false;
  unsigned long feedModeStart = 0;
};