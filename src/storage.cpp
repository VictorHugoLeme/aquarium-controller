#include "storage.h"
#include <Preferences.h>
#include <ArduinoJson.h>
#include <cstring>

static Preferences prefs;

static bool ehHexadecimal(char c) {
  return (c >= '0' && c <= '9') ||
         (c >= 'a' && c <= 'f') ||
         (c >= 'A' && c <= 'F');
}

// Converte cores antigas #RRGGBB para #RRGGBB00.
// No formato novo, o ultimo byte e o canal W (branco).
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

// Serializa a struct atual para um JsonDocument (define os campos válidos do padrão).
static void serializarPadrao(const PhotoperiodConfig &cfg, JsonDocument &doc) {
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

void salvarConfigLocal(const PhotoperiodConfig &cfg) {
  JsonDocument doc;
  serializarPadrao(cfg, doc);

  String jsonStr;
  serializeJson(doc, jsonStr);

  prefs.begin("aquario", false);
  if (prefs.isKey("cfg")) {
    prefs.remove("cfg");
  }
  prefs.putString("cfg_json", jsonStr);
  prefs.end();

  Serial.println("[NVS] Configuracao sincronizada e salva na Flash.");
}

void carregarConfigLocal(PhotoperiodConfig &cfg) {
  PhotoperiodConfig padrao;
  cfg = padrao;

  JsonDocument docPadrao;
  serializarPadrao(padrao, docPadrao);

  prefs.begin("aquario", true);
  bool temBinarioLegado = prefs.isKey("cfg");
  String salvoRaw = prefs.getString("cfg_json", "");
  prefs.end();

  if (salvoRaw.length() == 0) {
    if (temBinarioLegado) {
      Serial.println("[NVS] Migrando esquema antigo para JSON com campos padrao...");
    } else {
      Serial.println("[NVS] Nenhuma config salva. Gravando valores padrao...");
    }
    salvarConfigLocal(cfg);
    return;
  }

  JsonDocument docSalvo;
  if (deserializeJson(docSalvo, salvoRaw) != DeserializationError::Ok) {
    Serial.println("[NVS] JSON corrompido. Restaurando padrao...");
    salvarConfigLocal(cfg);
    return;
  }

  JsonObject objSalvo = docSalvo.as<JsonObject>();
  JsonObject objPadrao = docPadrao.as<JsonObject>();

  bool esquemaMudou = false;
  int adicionados = 0;
  int removidos = 0;

  for (JsonPair kv : objPadrao) {
    if (!objSalvo[kv.key()].is<JsonVariant>() || objSalvo[kv.key()].isNull()) {
      esquemaMudou = true;
      adicionados++;
      Serial.printf("[NVS DIFF] + Campo novo adicionado com padrao: %s\n", kv.key().c_str());
    }
  }

  for (JsonPair kv : objSalvo) {
    if (!objPadrao[kv.key()].is<JsonVariant>()) {
      esquemaMudou = true;
      removidos++;
      Serial.printf("[NVS DIFF] - Campo obsoleto removido: %s\n", kv.key().c_str());
    }
  }

  if (objSalvo["autoLuz"].is<bool>())             cfg.autoLuz = objSalvo["autoLuz"];
  if (objSalvo["nuvensAuto"].is<bool>())          cfg.nuvensAuto = objSalvo["nuvensAuto"];
  if (objSalvo["maxBrilho"].is<int>())            cfg.maxBrilho = objSalvo["maxBrilho"];

  if (objSalvo["corPlato"].is<const char*>()) {
    const char* hex = objSalvo["corPlato"];
    char corNormalizada[10];
    if (normalizarCorPlato(hex, corNormalizada)) {
      memcpy(cfg.corPlato, corNormalizada, sizeof(cfg.corPlato));

      // Regrava valores legados como RGBW explícito na próxima persistência.
      if (strlen(hex) == 7) {
        esquemaMudou = true;
      }
    }
  }

  if (objSalvo["minInicioPlato"].is<int>())       cfg.minInicioPlato = objSalvo["minInicioPlato"];
  if (objSalvo["minFimPlato"].is<int>())          cfg.minFimPlato = objSalvo["minFimPlato"];
  if (objSalvo["duracaoFadeIn"].is<int>())        cfg.duracaoFadeIn = objSalvo["duracaoFadeIn"];
  if (objSalvo["duracaoFadeOut"].is<int>())       cfg.duracaoFadeOut = objSalvo["duracaoFadeOut"];
  if (objSalvo["minFimNoturno"].is<int>())        cfg.minFimNoturno = objSalvo["minFimNoturno"];
  if (objSalvo["brilhoNoturno"].is<int>())        cfg.brilhoNoturno = objSalvo["brilhoNoturno"];
  if (objSalvo["co2Auto"].is<bool>())             cfg.co2Auto = objSalvo["co2Auto"];
  if (objSalvo["co2AntecipacaoMin"].is<int>())    cfg.co2AntecipacaoMin = objSalvo["co2AntecipacaoMin"];
  if (objSalvo["co2DesligarAntesMin"].is<int>())  cfg.co2DesligarAntesMin = objSalvo["co2DesligarAntesMin"];
  if (objSalvo["tempAlvo"].is<float>())           cfg.tempAlvo = objSalvo["tempAlvo"];
  if (objSalvo["histerese"].is<float>())          cfg.histerese = objSalvo["histerese"];

  if (esquemaMudou || temBinarioLegado) {
    Serial.printf("[NVS] Reconciliacao concluida (+%d / -%d). Atualizando Flash...\n", adicionados, removidos);
    salvarConfigLocal(cfg);
  } else {
    Serial.println("[NVS] Config carregada (esquema 100% compativel).");
  }
}