#include <Arduino.h>
#include <math.h>
#include "config.h"
#include "storage.h"
#include "lighting.h"
#include "hardware.h"
#include "network.h"
#include "serial_web.h"

static PhotoperiodConfig cfg;
static SystemState state;
static LightingEngine lighting;

static const unsigned long FEED_DURATION_MS  = 10UL * 60UL * 1000UL;
static const unsigned long LED_INTERVAL_MS   = 33UL;
static const unsigned long AUTO_INTERVAL_MS  = 1000UL;
static const unsigned long BLYNK_INTERVAL_MS = 10000UL;

// Cache leve da última leitura do RTC (atualizado apenas 1x por segundo)
static int ultimoMinutoBaseRTC = 0;
static unsigned long momentoSyncRTC = 0;

float obterMinutoContinuo() {
#if MODO_DEMO_RAPIDO
  unsigned long tempoNoCiclo = millis() % DEMO_DURACAO_MS;
  return ((float)tempoNoCiclo * 1440.0f) / (float)DEMO_DURACAO_MS;
#else
  // Interpola suavemente usando millis() sem sobrecarregar o barramento I2C do RTC
  float minutosDecorridos = (float)(millis() - momentoSyncRTC) / 60000.0f;
  if (minutosDecorridos < 0.0f) minutosDecorridos = 0.0f;
  if (minutosDecorridos > 1.0f) minutosDecorridos = 1.0f;
  return (float)ultimoMinutoBaseRTC + minutosDecorridos;
#endif
}

void executarAutomacao() {
  // 1. Temperatura do sensor DS18B20 via hardware.cpp
  float t = lerTemperaturaAgua();
  bool thermometer_fail = isnan(t);

  if (!thermometer_fail) {
    state.tempAtual = t;
  }

  // 2. Sincroniza com o RTC físico apenas 1 vez por segundo
#if !MODO_DEMO_RAPIDO
  int minRtc = obterMinutoDoDiaRTC();
  if (minRtc != ultimoMinutoBaseRTC || momentoSyncRTC == 0) {
    ultimoMinutoBaseRTC = minRtc;
    momentoSyncRTC = millis();
  }
#endif

  int minuteOfDay = (int)obterMinutoContinuo();

  // 3. Timeout do Modo Alimentação (10 min)
  if (state.feedModeActive && (millis() - state.feedModeStart >= FEED_DURATION_MS)) {
    state.feedModeActive = false;
    state.overrideFiltro = 0;
  }

  // 4. Filtro
  if (state.feedModeActive) {
    state.estadoFiltro = false;
  } else if (state.overrideFiltro == 0) {
    state.estadoFiltro = true;
  }

  // 5. CO2 Automático sincronizado com o platô
  if (cfg.co2Auto && state.overrideCo2 == 0) {
    int inicioCo2 = cfg.minInicioPlato - cfg.co2AntecipacaoMin;
    int fimCo2 = cfg.minFimPlato - cfg.co2DesligarAntesMin;
    state.estadoCo2 = (minuteOfDay >= inicioCo2 && minuteOfDay < fimCo2);
  }

  // 6. Termostato Duplo com Histerese usando state.tempAtual se termômetro estiver conectado
  if (!thermometer_fail) {
    if (state.overrideAquecedor == 0) {
      if (state.tempAtual <= (cfg.tempAlvo - cfg.histerese)) {
        state.estadoAquecedor = true;
      } else if (state.tempAtual >= cfg.tempAlvo) {
        state.estadoAquecedor = false;
      }
    }

    if (state.overrideChiller == 0) {
      if (state.tempAtual >= (cfg.tempAlvo + cfg.histerese)) {
        state.estadoChiller = true;
      } else if (state.tempAtual <= cfg.tempAlvo) {
        state.estadoChiller = false;
      }
    }
  }

  // 7. Chaves físicas, relés e LCD
  lerChavesFisicas(state);
  atualizarReles(state);
  atualizarDisplayLCD(state, isNetworkConnected());
}

void atualizarIluminacao() {
  float minuteFloat = obterMinutoContinuo();
  int brilhoMedio = lighting.update(minuteFloat, cfg, state.luzLigada);
  state.brilhoAtual = brilhoMedio;
  if (cfg.autoLuz) {
    state.luzLigada = (brilhoMedio > 0);
  }
}

void setup() {
  Serial.begin(115200);
  delay(200);
  webLog("\n[BOOT] Iniciando Controlador Modular...");

  carregarConfigLocal(cfg);
  initHardware();

  char dbgBuf[96];
  snprintf(dbgBuf, sizeof(dbgBuf), "[DEBUG] nuvensAuto=%d | MODO_DEMO_RAPIDO=%d", cfg.nuvensAuto, MODO_DEMO_RAPIDO);
  webLog(dbgBuf);

#if !MODO_DEMO_RAPIDO
  ultimoMinutoBaseRTC = obterMinutoDoDiaRTC();
  momentoSyncRTC = millis();
#endif

  lighting.begin();
  lighting.setModo(cfg.autoLuz ? LUZ_CIRCADIANO : LUZ_MANUAL_FULL);

  initNetwork(&cfg, &state, &lighting, []() {
    executarAutomacao();
    atualizarIluminacao();
  });

  initSerialWeb();
}

void loop() {
  static unsigned long lastLedMs = 0;
  static unsigned long lastAutoMs = 0;
  static unsigned long lastBlynkMs = 0;

  unsigned long now = millis();

  runNetwork();
  handleSerialWeb();
  verificarBotaoExterno(state);

  if (now - lastLedMs >= LED_INTERVAL_MS) {
    lastLedMs = now;
    atualizarIluminacao();
  }

  if (now - lastAutoMs >= AUTO_INTERVAL_MS) {
    lastAutoMs = now;
    executarAutomacao();
  }

  if (now - lastBlynkMs >= BLYNK_INTERVAL_MS) {
    lastBlynkMs = now;
    enviarTelemetriaBlynk();
  }
}