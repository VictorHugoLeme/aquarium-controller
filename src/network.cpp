#define BLYNK_MAX_SENDBYTES 512
#define BLYNK_MAX_READBYTES 512

#include "secrets.h"
#include "network.h"
#include "storage.h"
#include <WiFi.h>
#include <BlynkSimpleEsp32.h>
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <cstring>

#ifndef OTA_PASSWORD
  #define OTA_PASSWORD "SENHA_OTA_AQUARIO"
#endif

static PhotoperiodConfig* gCfg = nullptr;
static SystemState* gState = nullptr;
static LightingEngine* gLighting = nullptr;
static ForceUpdateCallback gForceUpdate = nullptr;
static bool otaInicializado = false;
static unsigned long lastWifiRetryMs = 0;

static float lastChartTempSent = NAN;
static unsigned long lastChartSentMs = 0;

static const unsigned long CHART_MIN_INTERVAL_MS = 120UL * 1000UL;        // Mínimo 60s entre pontos
static const unsigned long CHART_HEARTBEAT_MS    = 15UL * 60UL * 1000UL;  // Heartbeat a cada 15 min
static const float CHART_MIN_DELTA_C             = 0.2f;                  // Variação mínima de 0,2 °C


struct TelemetrySnapshot {
  float temp;
  int brilho;
  bool autoLuz;
  bool luzLigada;
  bool filtro;
  bool co2;
  bool aquecedor;
  bool chiller;
  bool swAq;
  bool swFi;
  bool swCo2;
  bool swCh;
  uint8_t cena;
  bool valid;
};

static TelemetrySnapshot lastSent = {};
static unsigned long lastTelemetrySentMs = 0;
static const unsigned long TELEMETRY_HEARTBEAT_MS = 10UL * 60UL * 1000UL;

static void manterConexaoWifiEOta() {
  unsigned long now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    otaInicializado = false;
    if (now - lastWifiRetryMs >= 10000UL) {
      lastWifiRetryMs = now;
      WiFi.reconnect();
    }
    return;
  }

  if (!otaInicializado) {
    ArduinoOTA.setHostname("aquario-esp32");
    ArduinoOTA.setPort(3232);
    ArduinoOTA.setPassword(OTA_PASSWORD);

    ArduinoOTA.onStart([]() {
      String tipo = (ArduinoOTA.getCommand() == U_FLASH) ? "Firmware" : "Filesystem";
      Serial.println("\n[OTA] Iniciando atualizacao (" + tipo + ")...");
    });

    ArduinoOTA.onEnd([]() {
      Serial.println("\n[OTA] Atualizacao concluida! Reiniciando...");
    });

    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
      Serial.printf("[OTA] Progresso: %u%%\r", (progress * 100U) / total);
    });

    ArduinoOTA.onError([](ota_error_t error) {
      Serial.printf("\n[OTA ERRO] Codigo: %u\n", error);
    });

    ArduinoOTA.begin();
    otaInicializado = true;
    Serial.print("[OTA] Pronto em ");
    Serial.println(WiFi.localIP());
  }

  ArduinoOTA.handle();
}

static bool ehHexadecimal(char c) {
  return (c >= '0' && c <= '9') ||
         (c >= 'a' && c <= 'f') ||
         (c >= 'A' && c <= 'F');
}

// Normaliza #RRGGBB para #RRGGBB00 e aceita #RRGGBBAA.
// O byte AA e o canal W, nunca transparencia.
static bool normalizarCorPlato(const char* origem, char destino[10]) {
  if (!origem || origem[0] != '#') return false;

  const size_t tamanho = strlen(origem);
  if (tamanho != 7 && tamanho != 9) return false;

  for (size_t i = 1; i < tamanho; i++) {
    if (!ehHexadecimal(origem[i])) return false;
  }

  memcpy(destino, origem, tamanho);
  if (tamanho == 7) {
    destino[7] = '0';
    destino[8] = '0';
    destino[9] = '\0';
  } else {
    destino[9] = '\0';
  }
  return true;
}

static void preencherJsonConfig(const PhotoperiodConfig& cfg, JsonDocument& doc) {
  doc["autoLuz"]             = cfg.autoLuz;
  doc["nuvensAuto"]          = cfg.nuvensAuto;
  doc["maxBrilho"]           = cfg.maxBrilho;
  doc["corPlato"]            = cfg.corPlato;
  doc["minInicioPlato"]      = cfg.minInicioPlato;
  doc["minFimPlato"]         = cfg.minFimPlato;
  doc["duracaoFadeIn"]       = cfg.duracaoFadeIn;
  doc["duracaoFadeOut"]      = cfg.duracaoFadeOut;
  doc["minFimNoturno"]       = cfg.minFimNoturno;
  doc["brilhoNoturno"]       = cfg.brilhoNoturno;
  doc["co2Auto"]             = cfg.co2Auto;
  doc["co2AntecipacaoMin"]   = cfg.co2AntecipacaoMin;
  doc["co2DesligarAntesMin"] = cfg.co2DesligarAntesMin;
  doc["tempAlvo"]            = cfg.tempAlvo;
  doc["histerese"]           = cfg.histerese;
}

static void aplicarJsonConfig(JsonObject doc) {
  if (!gCfg) return;

  if (doc["autoLuz"].is<bool>())              gCfg->autoLuz = doc["autoLuz"];
  if (doc["nuvensAuto"].is<bool>())           gCfg->nuvensAuto = doc["nuvensAuto"];
  if (doc["maxBrilho"].is<int>())             gCfg->maxBrilho = doc["maxBrilho"];

  if (doc["corPlato"].is<const char*>()) {
    const char* hex = doc["corPlato"];
    char corNormalizada[10];
    if (normalizarCorPlato(hex, corNormalizada)) {
      memcpy(gCfg->corPlato, corNormalizada, sizeof(gCfg->corPlato));
    }
  }

  if (doc["minInicioPlato"].is<int>())        gCfg->minInicioPlato = doc["minInicioPlato"];
  if (doc["minFimPlato"].is<int>())           gCfg->minFimPlato = doc["minFimPlato"];
  if (doc["duracaoFadeIn"].is<int>())         gCfg->duracaoFadeIn = doc["duracaoFadeIn"];
  if (doc["duracaoFadeOut"].is<int>())        gCfg->duracaoFadeOut = doc["duracaoFadeOut"];
  if (doc["minFimNoturno"].is<int>())         gCfg->minFimNoturno = doc["minFimNoturno"];
  if (doc["brilhoNoturno"].is<int>())         gCfg->brilhoNoturno = doc["brilhoNoturno"];
  if (doc["co2Auto"].is<bool>())              gCfg->co2Auto = doc["co2Auto"];
  if (doc["co2AntecipacaoMin"].is<int>())     gCfg->co2AntecipacaoMin = doc["co2AntecipacaoMin"];
  if (doc["co2DesligarAntesMin"].is<int>())   gCfg->co2DesligarAntesMin = doc["co2DesligarAntesMin"];
  if (doc["tempAlvo"].is<float>())            gCfg->tempAlvo = doc["tempAlvo"];
  if (doc["histerese"].is<float>())           gCfg->histerese = doc["histerese"];
}

BLYNK_CONNECTED() {
  Blynk.syncVirtual(V2);
}

BLYNK_WRITE(V2) {
  if (!gCfg) return;

  String raw = param.asStr();
  JsonDocument doc;
  if (deserializeJson(doc, raw) == DeserializationError::Ok) {
    JsonObject obj = doc.as<JsonObject>();
    bool faltandoCampo = !obj["nuvensAuto"].is<bool>();
    bool corLegada = false;

    if (obj["corPlato"].is<const char*>()) {
      const char* corRecebida = obj["corPlato"];
      corLegada = corRecebida && strlen(corRecebida) == 7 &&
                  corRecebida[0] == '#';
    }

    aplicarJsonConfig(obj);
    salvarConfigLocal(*gCfg);

    if (faltandoCampo || corLegada) {
      JsonDocument docAtualizado;
      preencherJsonConfig(*gCfg, docAtualizado);
      String novoV2;
      serializeJson(docAtualizado, novoV2);
      Blynk.virtualWrite(V2, novoV2);
      Serial.println("[BLYNK] V2 atualizado na nuvem com novos campos padrao.");
    }
  }
}

BLYNK_WRITE(V1) {
  if (!gCfg || !gState || !gLighting) return;

  String raw = param.asStr();
  Serial.println("[BLYNK CMD] " + raw);

  JsonDocument doc;
  if (deserializeJson(doc, raw) != DeserializationError::Ok) return;

  const char* cmd = doc["cmd"] | "";

  if (strcmp(cmd, "toggle_filtro") == 0) {
    gState->estadoFiltro = !gState->estadoFiltro;
    gState->overrideFiltro = gState->estadoFiltro ? 1 : 2;
  } else if (strcmp(cmd, "toggle_co2") == 0) {
    gCfg->co2Auto = false;
    gState->estadoCo2 = !gState->estadoCo2;
    gState->overrideCo2 = gState->estadoCo2 ? 1 : 2;
  } else if (strcmp(cmd, "toggle_aquecedor") == 0) {
    gState->estadoAquecedor = !gState->estadoAquecedor;
    gState->overrideAquecedor = gState->estadoAquecedor ? 1 : 2;
  } else if (strcmp(cmd, "toggle_chiller") == 0) {
    gState->estadoChiller = !gState->estadoChiller;
    gState->overrideChiller = gState->estadoChiller ? 1 : 2;
  } else if (strcmp(cmd, "toggle_luz") == 0) {
    gCfg->autoLuz = false;
    gState->luzLigada = !gState->luzLigada;
    gLighting->setModo(LUZ_MANUAL_FULL);
  } else if (strcmp(cmd, "auto_luz") == 0) {
    gCfg->autoLuz = true;
    gState->luzLigada = true;
    gLighting->setModo(LUZ_CIRCADIANO);
  } else if (strcmp(cmd, "set_manual") == 0) {
    gCfg->autoLuz = false;
    uint8_t br = doc["brilho"] | (uint8_t)gCfg->maxBrilho;
    const char* cor = doc["cor"] | gCfg->corPlato;
    gState->luzLigada = (br > 0);
    gLighting->ativarCenaManual(br, cor);
  } else if (strcmp(cmd, "set_spot") == 0) {
    gCfg->autoLuz = false;
    gState->luzLigada = true;
    float x = doc["x"] | 0.50f;
    float larg = doc["largura"] | 0.22f;
    uint8_t br = doc["brilho"] | 85;
    uint8_t bg = doc["fundo"] | 5;
    const char* cor = doc["cor"] | nullptr;
    gLighting->ativarCenaSpot(x, larg, br, bg, cor);
  } else if (strcmp(cmd, "set_cena") == 0) {
    const char* nome = doc["nome"] | "";
    if (gLighting->ativarCenaPorNome(nome)) {
      bool ehAuto = (strcmp(nome, "circadiano") == 0);
      gCfg->autoLuz = ehAuto;
      gState->luzLigada = true;
    }
  } else if (strcmp(cmd, "set_fotoperiodo") == 0) {
    aplicarJsonConfig(doc.as<JsonObject>());
    gState->overrideCo2 = 0;
    gState->overrideAquecedor = 0;
    gState->overrideChiller = 0;

    if (gCfg->autoLuz) {
      gLighting->setModo(LUZ_CIRCADIANO);
    }

    salvarConfigLocal(*gCfg);

    JsonDocument docV2;
    preencherJsonConfig(*gCfg, docV2);
    String strV2;
    serializeJson(docV2, strV2);
    Blynk.virtualWrite(V2, strV2);
  }

  if (gForceUpdate) gForceUpdate();
  enviarTelemetriaBlynk();
}

void initNetwork(
  PhotoperiodConfig* cfgPtr,
  SystemState* statePtr,
  LightingEngine* lightingPtr,
  ForceUpdateCallback onForceUpdate
) {
  gCfg = cfgPtr;
  gState = statePtr;
  gLighting = lightingPtr;
  gForceUpdate = onForceUpdate;

  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Blynk.config(BLYNK_AUTH_TOKEN);
  Blynk.connect(3000);
}

void runNetwork() {
  manterConexaoWifiEOta();

  if (WiFi.status() == WL_CONNECTED) {
    Blynk.run();
  }
}

bool isNetworkConnected() {
  return Blynk.connected();
}

static void enviarTemperaturaGraficoBlynk(float tempArredondada, unsigned long now) {
  if (!Blynk.connected()) return;

  bool primeiroEnvio = isnan(lastChartTempSent);
  bool tempoMinimoAtingido = primeiroEnvio || ((now - lastChartSentMs) >= CHART_MIN_INTERVAL_MS);
  if (!tempoMinimoAtingido) return;

  bool variouSuficiente = primeiroEnvio || (fabsf(tempArredondada - lastChartTempSent) >= CHART_MIN_DELTA_C);
  bool heartbeat = primeiroEnvio || ((now - lastChartSentMs) >= CHART_HEARTBEAT_MS);

  if (!variouSuficiente && !heartbeat) return;

  Blynk.virtualWrite(V4, tempArredondada);
  lastChartTempSent = tempArredondada;
  lastChartSentMs = now;
}

void enviarTelemetriaBlynk() {
  if (!Blynk.connected() || !gCfg || !gState || !gLighting) return;

  TelemetrySnapshot nowSnap;
  nowSnap.temp = roundf(gState->tempAtual * 10.0f) / 10.0f;
  nowSnap.brilho = (gState->brilhoAtual / 5) * 5;
  nowSnap.autoLuz = gCfg->autoLuz;
  nowSnap.luzLigada = gState->luzLigada;
  nowSnap.filtro = gState->swFiltroAuto && gState->estadoFiltro;
  nowSnap.co2 = gState->swCo2Auto && gState->estadoCo2;
  nowSnap.aquecedor = gState->swAquecedorAuto && gState->estadoAquecedor;
  nowSnap.chiller = gState->swChillerAuto && gState->estadoChiller;
  nowSnap.swAq = gState->swAquecedorAuto;
  nowSnap.swFi = gState->swFiltroAuto;
  nowSnap.swCo2 = gState->swCo2Auto;
  nowSnap.swCh = gState->swChillerAuto;
  nowSnap.cena = (uint8_t)gLighting->getModo();
  nowSnap.valid = true;

  unsigned long now = millis();
  bool changed = !lastSent.valid || memcmp(&lastSent, &nowSnap, sizeof(TelemetrySnapshot)) != 0;
  bool heartbeat = !lastSent.valid || (now - lastTelemetrySentMs) >= TELEMETRY_HEARTBEAT_MS;
  if (!changed && !heartbeat) return;

  JsonDocument doc;
  doc["temp"]      = nowSnap.temp;
  doc["brilho"]    = nowSnap.brilho;
  doc["autoLuz"]   = nowSnap.autoLuz;
  doc["luzLigada"] = nowSnap.luzLigada;
  doc["filtro"]    = nowSnap.filtro;
  doc["co2"]       = nowSnap.co2;
  doc["aquecedor"] = nowSnap.aquecedor;
  doc["chiller"]   = nowSnap.chiller;
  doc["cena"]      = nowSnap.cena;

  JsonArray chaves = doc["chaves"].to<JsonArray>();
  chaves.add(nowSnap.swAq ? 1 : 0);
  chaves.add(nowSnap.swFi ? 1 : 0);
  chaves.add(nowSnap.swCo2 ? 1 : 0);
  chaves.add(nowSnap.swCh ? 1 : 0);

  char payload[512];
  serializeJson(doc, payload, sizeof(payload));
  Blynk.virtualWrite(V0, payload);

  enviarTemperaturaGraficoBlynk(nowSnap.temp, now);

  lastSent = nowSnap;
  lastTelemetrySentMs = now;
}