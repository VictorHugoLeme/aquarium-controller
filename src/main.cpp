#include <Arduino.h>
#include <math.h>
#include "config.h"
#include "storage.h"
#include "lighting.h"
#include "hardware.h"
#include "network.h"
#include "serial_web.h"
#include "config_json.h"
#include <WiFi.h>
#include <esp_task_wdt.h>

static PhotoperiodConfig cfg;
static SystemState state;
static LightingEngine lighting;

static const unsigned long FEED_DURATION_MS  = 10UL * 60UL * 1000UL;
static const unsigned long LED_INTERVAL_MS   = 33UL;
static const unsigned long AUTO_INTERVAL_MS  = 1000UL;
static const unsigned long MQTT_INTERVAL_MS  = 10000UL;
static const unsigned long NTP_RETRY_MS      = 5UL * 1000UL;
static const unsigned long NTP_RESYNC_MS     = 24UL * 60UL * 60UL * 1000UL; // Ressincroniza o RTC 1x/dia
static const uint32_t WDT_TIMEOUT_MS         = 30000; // > pior caso do handshake TLS

// Estado "automatico" do termostato (com histerese), independente dos overrides
static bool autoAquecedor = false;
static bool autoChiller = false;

// Cache leve da última leitura do RTC (atualizado apenas 1x por segundo)
static int ultimoMinutoBaseRTC = 0;
static unsigned long momentoSyncRTC = 0;

// Minuto real do dia, interpolado com millis() entre leituras do RTC
float obterMinutoContinuo() {
  float minutosDecorridos = (float)(millis() - momentoSyncRTC) / 60000.0f;
  if (minutosDecorridos < 0.0f) minutosDecorridos = 0.0f;
  if (minutosDecorridos > 1.0f) minutosDecorridos = 1.0f;
  return (float)ultimoMinutoBaseRTC + minutosDecorridos;
}

// Minuto usado pela iluminação: real, ou acelerado durante a demo
// (24 h em DEMO_DURACAO_MS, começando um pouco antes do nascer do sol).
float obterMinutoIluminacao() {
  if (!state.demoAtivo) return obterMinutoContinuo();

  unsigned long tempoNoCiclo = (millis() - state.demoInicioMs) % DEMO_DURACAO_MS;
  float inicio = (float)(cfg.minInicioPlato - cfg.duracaoFadeIn - 45 - DEMO_ANTECEDENCIA_MIN);
  float minuto = inicio + ((float)tempoNoCiclo * 1440.0f) / (float)DEMO_DURACAO_MS;
  return fmodf(fmodf(minuto, 1440.0f) + 1440.0f, 1440.0f);
}

static bool resolverOverride(Override ovr, bool valorAuto) {
  if (ovr == OVR_ON) return true;
  if (ovr == OVR_OFF) return false;
  return valorAuto;
}

static void expirarOverride(Override& ovr, unsigned long desde, unsigned long agora, const char* nome) {
  if (ovr != OVR_AUTO && agora - desde >= OVERRIDE_TIMEOUT_MS) {
    ovr = OVR_AUTO;
    webLogf("[AUTO] Override de %s expirou. Voltando ao automatico.", nome);
  }
}

static void atualizarSensor() {
  float t = lerTemperaturaAgua();
  if (!isnan(t)) {
    state.tempAtual = t;
    state.falhasSensor = 0;
    if (!state.sensorOk) webLog("[TEMP] Sensor DS18B20 OK.");
    state.sensorOk = true;
    return;
  }

  if (state.falhasSensor < 255) state.falhasSensor++;
  if (state.falhasSensor >= FALHAS_SENSOR_MAX) {
    if (state.falhasSensor == FALHAS_SENSOR_MAX) {
      webLog("[TEMP] FALHA no sensor DS18B20! Aquecedor e chiller desligados por seguranca.");
    }
    state.sensorOk = false;
  }
}

void executarAutomacao() {
  unsigned long agora = millis();

  // 1. Temperatura do sensor DS18B20
  atualizarSensor();

  // 2. Sincroniza com o RTC físico apenas 1 vez por segundo
  int minRtc = obterMinutoDoDiaRTC();
  if (minRtc != ultimoMinutoBaseRTC || momentoSyncRTC == 0) {
    ultimoMinutoBaseRTC = minRtc;
    momentoSyncRTC = agora;
  }

  // Automação (CO2) sempre no relógio real, mesmo durante a demo
  int minuteOfDay = (int)obterMinutoContinuo();

  // Demo da iluminação expira sozinha
  if (state.demoAtivo && agora - state.demoInicioMs >= DEMO_TIMEOUT_MS) {
    state.demoAtivo = false;
    webLog("[DEMO] Tempo esgotado. Demo rapida desligada.");
  }
  lighting.setModoDemo(state.demoAtivo);

  // 3. Expiração dos overrides manuais
  expirarOverride(state.overrideFiltro,    state.overrideFiltroMs,    agora, "filtro");
  expirarOverride(state.overrideCo2,       state.overrideCo2Ms,       agora, "CO2");
  expirarOverride(state.overrideAquecedor, state.overrideAquecedorMs, agora, "aquecedor");
  expirarOverride(state.overrideChiller,   state.overrideChillerMs,   agora, "chiller");

  // 4. Timeout do Modo Alimentação (10 min)
  if (state.feedModeActive && (agora - state.feedModeStart >= FEED_DURATION_MS)) {
    state.feedModeActive = false;
  }

  // 5. Filtro (padrão: ligado)
  state.estadoFiltro = state.feedModeActive ? false : resolverOverride(state.overrideFiltro, true);

  // 6. CO2 sincronizado com o platô (janela pode cruzar a meia-noite)
  bool co2Janela = minutoNaJanela(minuteOfDay,
                                  cfg.minInicioPlato - cfg.co2AntecipacaoMin,
                                  cfg.minFimPlato - cfg.co2DesligarAntesMin);
  state.estadoCo2 = resolverOverride(state.overrideCo2, cfg.co2Auto && co2Janela);

  // 7. Termostato duplo com histerese
  if (state.sensorOk) {
    if (state.tempAtual <= cfg.tempAlvo - cfg.histerese) autoAquecedor = true;
    else if (state.tempAtual >= cfg.tempAlvo)            autoAquecedor = false;

    if (state.tempAtual >= cfg.tempAlvo + cfg.histerese) autoChiller = true;
    else if (state.tempAtual <= cfg.tempAlvo)            autoChiller = false;
  } else {
    autoAquecedor = false;
    autoChiller = false;
  }

  state.estadoAquecedor = resolverOverride(state.overrideAquecedor, autoAquecedor);
  state.estadoChiller   = resolverOverride(state.overrideChiller, autoChiller);

  // 8. Corte de segurança do aquecedor: vale até sobre override ON
  if (state.estadoAquecedor &&
      (!state.sensorOk || state.tempAtual >= cfg.tempAlvo + MARGEM_CORTE_AQUECEDOR)) {
    state.estadoAquecedor = false;
  }

  // 9. Aquecedor e chiller mutuamente exclusivos. O automático já não liga os dois
  //    (histerese >= 0,1 °C); só overrides manuais podem gerar conflito.
  if (state.estadoAquecedor && state.estadoChiller) {
    bool forcadoAq = (state.overrideAquecedor == OVR_ON);
    bool forcadoCh = (state.overrideChiller == OVR_ON);
    bool aquecedorVence;
    if (forcadoAq != forcadoCh) {
      aquecedorVence = forcadoAq;                // override vence o automático
    } else {
      // Ambos forçados: vence o comando mais recente (comparação segura com overflow do millis)
      aquecedorVence = (long)(state.overrideAquecedorMs - state.overrideChillerMs) > 0;
    }
    if (aquecedorVence) state.estadoChiller = false;
    else                state.estadoAquecedor = false;
  }

  // 10. Chaves físicas, relés e LCD
  lerChavesFisicas(state);
  atualizarReles(state);
  atualizarDisplayLCD(state, isNetworkConnected());
}

void atualizarIluminacao() {
  float minuteFloat = obterMinutoIluminacao();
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

  webLogf("[DEBUG] nuvensAuto=%d", cfg.nuvensAuto);

  initNetwork(&cfg, &state, &lighting, []() {
    executarAutomacao();
    atualizarIluminacao();
  });
  iniciarNTP();

  // Base inicial do RTC; é atualizada novamente quando o NTP sincronizar
  ultimoMinutoBaseRTC = obterMinutoDoDiaRTC();

  char logHora[64];
  snprintf(logHora, sizeof(logHora), "[RTC] Minuto do dia lido: %d (%02d:%02d)", ultimoMinutoBaseRTC, ultimoMinutoBaseRTC / 60, ultimoMinutoBaseRTC % 60);
  webLog(logHora);
  
  momentoSyncRTC = millis();

  lighting.begin();
  lighting.setModo(cfg.autoLuz ? LUZ_CIRCADIANO : LUZ_MANUAL_FULL);

  initSerialWeb();

  // Watchdog: reinicia o ESP se o loop travar (relés nunca ficam presos)
  esp_task_wdt_config_t wdtCfg = {
    .timeout_ms = WDT_TIMEOUT_MS,
    .idle_core_mask = 0,
    .trigger_panic = true,
  };
  esp_task_wdt_reconfigure(&wdtCfg);
  esp_task_wdt_add(NULL);
}

static void manterRTCSincronizado(unsigned long now) {
  static bool rtcSincronizado = false;
  static unsigned long ultimaTentativaMs = 0;
  static unsigned long ultimoSyncMs = 0;

  if (rtcSincronizado && now - ultimoSyncMs >= NTP_RESYNC_MS) rtcSincronizado = false;
  if (rtcSincronizado || WiFi.status() != WL_CONNECTED) return;
  if (ultimaTentativaMs != 0 && now - ultimaTentativaMs < NTP_RETRY_MS) return;
  ultimaTentativaMs = now;

  if (!sincronizarRTCComNTP()) return;
  rtcSincronizado = true;
  ultimoSyncMs = now;

  ultimoMinutoBaseRTC = obterMinutoDoDiaRTC();
  momentoSyncRTC = millis();
}

void loop() {
  esp_task_wdt_reset();

  static unsigned long lastLedMs = 0;
  static unsigned long lastAutoMs = 0;
  static unsigned long lastMqttMs = 0;

  unsigned long now = millis();

  manterRTCSincronizado(now);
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

  if (now - lastMqttMs >= MQTT_INTERVAL_MS) {
    lastMqttMs = now;
    enviarTelemetria();
  }
}