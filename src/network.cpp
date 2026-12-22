#include "secrets.h"
#include "network.h"
#include "storage.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <ArduinoOTA.h>
#include <cstring>
#include <esp_task_wdt.h>
#include "config_json.h"
#include "serial_web.h"

#ifndef OTA_PASSWORD
  #define OTA_PASSWORD "SENHA_OTA_AQUARIO"
#endif

#ifndef MQTT_CLIENT_ID
  #define MQTT_CLIENT_ID "aquario-esp32"
#endif

#ifndef MQTT_USER
  #define MQTT_USER ""
#endif

#ifndef MQTT_PASS
  #define MQTT_PASS ""
#endif

static const char* TOPIC_STATUS = "aquario/status";
static const char* TOPIC_CMD    = "aquario/cmd";
static const char* TOPIC_CONFIG = "aquario/config";
static const char* TOPIC_ONLINE = "aquario/online";

static const unsigned long MQTT_RETRY_MIN_MS = 5000UL;
static const unsigned long MQTT_RETRY_MAX_MS = 120000UL;
static unsigned long mqttRetryIntervalMs = MQTT_RETRY_MIN_MS;

static PhotoperiodConfig* gCfg = nullptr;
static SystemState* gState = nullptr;
static LightingEngine* gLighting = nullptr;
static ForceUpdateCallback gForceUpdate = nullptr;

static WiFiClientSecure mqttTlsClient;
static PubSubClient mqttClient(mqttTlsClient);

static bool otaInicializado = false;
static unsigned long lastWifiRetryMs = 0;
static unsigned long lastMqttRetryMs = 0;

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
  bool sensorOk;
  bool demo;
  bool valid;
};

// Variacao minima de temperatura para publicar (evita ruido do DS18B20 de 0,0625 °C)
static const float TELEMETRY_TEMP_DEADBAND = 0.15f;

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
      webLogf("[OTA] Iniciando atualizacao (%s)...",
              ArduinoOTA.getCommand() == U_FLASH ? "Firmware" : "Filesystem");
    });

    ArduinoOTA.onEnd([]() {
      webLog("[OTA] Atualizacao concluida! Reiniciando...");
    });

    ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
      esp_task_wdt_reset(); // O upload bloqueia o loop; mantem o watchdog alimentado
      Serial.printf("[OTA] Progresso: %u%%\r", (progress * 100U) / total);
    });

    ArduinoOTA.onError([](ota_error_t error) {
      webLogf("[OTA ERRO] Codigo: %u", (unsigned)error);
    });

    ArduinoOTA.begin();
    otaInicializado = true;
    webLogf("[OTA] Pronto em %s", WiFi.localIP().toString().c_str());
  }

  ArduinoOTA.handle();
}

static void publicarConfigRetida() {
  if (!mqttClient.connected() || !gCfg) return;
  JsonDocument doc;
  configParaJson(*gCfg, doc);
  char payload[512];
  serializeJson(doc, payload, sizeof(payload));
  mqttClient.publish(TOPIC_CONFIG, payload, true);
}

static void aplicarJsonConfig(JsonObjectConst doc) {
  if (gCfg) aplicarJsonNaConfig(doc, *gCfg);
}

static void definirOverride(Override& ovr, unsigned long& desde, bool ligado) {
  ovr = ligado ? OVR_ON : OVR_OFF;
  desde = millis();
}

static void processarComandoJson(JsonObjectConst doc) {
  if (!gCfg || !gState || !gLighting) return;

  const char* cmd = doc["cmd"] | "";

  if (strcmp(cmd, "toggle_filtro") == 0) {
    gState->estadoFiltro = !gState->estadoFiltro;
    definirOverride(gState->overrideFiltro, gState->overrideFiltroMs, gState->estadoFiltro);
  } else if (strcmp(cmd, "toggle_co2") == 0) {
    // Override de runtime: nao altera cfg.co2Auto (que seria persistido no proximo save)
    gState->estadoCo2 = !gState->estadoCo2;
    definirOverride(gState->overrideCo2, gState->overrideCo2Ms, gState->estadoCo2);
  } else if (strcmp(cmd, "toggle_aquecedor") == 0) {
    gState->estadoAquecedor = !gState->estadoAquecedor;
    definirOverride(gState->overrideAquecedor, gState->overrideAquecedorMs, gState->estadoAquecedor);
    // Exclusão mútua: forçar o aquecedor libera um chiller forçado
    if (gState->estadoAquecedor && gState->overrideChiller == OVR_ON) {
      gState->overrideChiller = OVR_AUTO;
    }
  } else if (strcmp(cmd, "toggle_chiller") == 0) {
    gState->estadoChiller = !gState->estadoChiller;
    definirOverride(gState->overrideChiller, gState->overrideChillerMs, gState->estadoChiller);
    // Exclusão mútua: forçar o chiller libera um aquecedor forçado
    if (gState->estadoChiller && gState->overrideAquecedor == OVR_ON) {
      gState->overrideAquecedor = OVR_AUTO;
    }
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
    // Atenção: `doc["cor"] | nullptr` deduz T = nullptr_t e SEMPRE devolve nullptr.
    // as<const char*>() devolve a string, ou nullptr se o campo não for string.
    const char* cor = doc["cor"].as<const char*>();
    gLighting->ativarCenaSpot(x, larg, br, bg, cor);
  } else if (strcmp(cmd, "set_demo") == 0) {
    // {"cmd":"set_demo","on":true} — demo rápida do ciclo circadiano (expira sozinha)
    bool ligar = doc["on"] | false;
    gState->demoAtivo = ligar;
    if (ligar) {
      gState->demoInicioMs = millis();
      gCfg->autoLuz = true;
      gState->luzLigada = true;
      gLighting->setModo(LUZ_CIRCADIANO);
    }
    gLighting->setModoDemo(ligar);
    webLogf("[DEMO] Demo rapida %s.", ligar ? "ligada (desliga sozinha em 10 min)" : "desligada");
  } else if (strcmp(cmd, "set_gradiente") == 0) {
    // {"cmd":"set_gradiente","brilho":80,"stops":[{"p":0,"c":"#0033ff00"}, ...]}
    GradientStop stops[GRADIENTE_MAX_STOPS];
    uint8_t n = 0;
    for (JsonObjectConst s : doc["stops"].as<JsonArrayConst>()) {
      if (n >= GRADIENTE_MAX_STOPS) break;
      if (!s["p"].is<float>()) continue;
      ColorRGBW cor;
      if (!lerCorHexRGBW(s["c"].as<const char*>(), cor)) continue;
      stops[n++] = {s["p"].as<float>(), cor};
    }
    uint8_t br = constrain(doc["brilho"] | 80, 0, 100);
    if (gLighting->ativarCenaGradiente(stops, n, br)) {
      gCfg->autoLuz = false;
      gState->luzLigada = br > 0;
    } else {
      webLogf("[MQTT] set_gradiente ignorado: %u parada(s) valida(s), minimo %u", n, GRADIENTE_MIN_STOPS);
    }
  } else if (strcmp(cmd, "set_cena") == 0) {
    const char* nome = doc["nome"] | "";
    if (gLighting->ativarCenaPorNome(nome)) {
      bool ehAuto = (strcmp(nome, "circadiano") == 0);
      gCfg->autoLuz = ehAuto;
      gState->luzLigada = true;
    }
  } else if (strcmp(cmd, "set_fotoperiodo") == 0) {
    aplicarJsonConfig(doc);
    gState->overrideCo2 = OVR_AUTO;
    gState->overrideAquecedor = OVR_AUTO;
    gState->overrideChiller = OVR_AUTO;

    if (gCfg->autoLuz) {
      gLighting->setModo(LUZ_CIRCADIANO);
    }

    salvarConfigLocal(*gCfg);
    publicarConfigRetida();
  }

  if (gForceUpdate) gForceUpdate();
  lastSent.valid = false; // Força publicação imediata após comando
  enviarTelemetria();
}

static void onMqttMessage(char* topic, byte* payload, unsigned int length) {
  JsonDocument doc;
  if (deserializeJson(doc, (const char*)payload, length) != DeserializationError::Ok) return;
  JsonObjectConst obj = doc.as<JsonObjectConst>();
  if (obj.isNull()) return;

  if (strcmp(topic, TOPIC_CMD) == 0) {
    webLogf("[MQTT CMD] %.*s", (int)min(length, 100u), (const char*)payload);
    processarComandoJson(obj);
  } else if (strcmp(topic, TOPIC_CONFIG) == 0) {
    bool faltandoCampo = !obj["nuvensAuto"].is<bool>();
    bool corLegada = false;
    if (obj["corPlato"].is<const char*>()) {
      const char* corRecebida = obj["corPlato"];
      corLegada = corRecebida && strlen(corRecebida) == 7 && corRecebida[0] == '#';
    }

    aplicarJsonConfig(obj);
    salvarConfigLocal(*gCfg); // So grava na flash se algo mudou

    if (faltandoCampo || corLegada) {
      publicarConfigRetida();
      webLog("[MQTT] Config retida atualizada com novos campos padrao.");
    }
    if (gForceUpdate) gForceUpdate();
  }
}

static void manterMqtt() {
  unsigned long now = millis();
  if (WiFi.status() != WL_CONNECTED) return;

  if (!mqttClient.connected() && (now - lastMqttRetryMs >= mqttRetryIntervalMs)) {
    lastMqttRetryMs = now;
    // TODO: trocar setInsecure() por setCACert() com a CA do EMQX Cloud
    mqttTlsClient.setInsecure();
    mqttTlsClient.setHandshakeTimeout(8);
    mqttClient.setServer(MQTT_HOST, MQTT_PORT);
    mqttClient.setBufferSize(1024);
    mqttClient.setSocketTimeout(5);
    mqttClient.setCallback(onMqttMessage);

    // Last Will: o broker publica "0" retido em aquario/online se o ESP cair
    bool ok = (strlen(MQTT_USER) > 0)
      ? mqttClient.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASS, TOPIC_ONLINE, 1, true, "0")
      : mqttClient.connect(MQTT_CLIENT_ID, TOPIC_ONLINE, 1, true, "0");

    if (ok) {
      webLog("[MQTT] Conectado ao EMQX Cloud.");
      mqttRetryIntervalMs = MQTT_RETRY_MIN_MS;
      mqttClient.publish(TOPIC_ONLINE, "1", true);
      mqttClient.subscribe(TOPIC_CMD);
      mqttClient.subscribe(TOPIC_CONFIG);
      lastSent.valid = false;
      enviarTelemetria();
    } else {
      // Backoff exponencial: cada tentativa TLS bloqueia o loop por alguns segundos
      mqttRetryIntervalMs = min(mqttRetryIntervalMs * 2, MQTT_RETRY_MAX_MS);
      webLogf("[MQTT] Falha na conexao (state=%d). Nova tentativa em %lus",
              mqttClient.state(), mqttRetryIntervalMs / 1000UL);
    }
  }

  if (mqttClient.connected()) {
    mqttClient.loop();
  }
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

  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

void runNetwork() {
  manterConexaoWifiEOta();
  manterMqtt();
}

bool isNetworkConnected() {
  return mqttClient.connected();
}

void enviarTelemetria() {
  if (!mqttClient.connected() || !gCfg || !gState || !gLighting) return;

  TelemetrySnapshot nowSnap;
  memset(&nowSnap, 0, sizeof(nowSnap)); // Zera padding: o snapshot e comparado com memcmp
  float tempArred = roundf(gState->tempAtual * 10.0f) / 10.0f;
  nowSnap.temp = (lastSent.valid && fabsf(gState->tempAtual - lastSent.temp) < TELEMETRY_TEMP_DEADBAND)
    ? lastSent.temp
    : tempArred;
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
  nowSnap.sensorOk = gState->sensorOk;
  nowSnap.demo = gState->demoAtivo;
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
  doc["sensorOk"]  = nowSnap.sensorOk;
  doc["demo"]      = nowSnap.demo;

  JsonArray chaves = doc["chaves"].to<JsonArray>();
  chaves.add(nowSnap.swAq ? 1 : 0);
  chaves.add(nowSnap.swFi ? 1 : 0);
  chaves.add(nowSnap.swCo2 ? 1 : 0);
  chaves.add(nowSnap.swCh ? 1 : 0);

  char payload[512];
  serializeJson(doc, payload, sizeof(payload));
  mqttClient.publish(TOPIC_STATUS, payload, true);

  lastSent = nowSnap;
  lastTelemetrySentMs = now;
}