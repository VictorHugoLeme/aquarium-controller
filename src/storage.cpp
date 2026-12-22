#include "storage.h"
#include "config_json.h"
#include "serial_web.h"
#include <Preferences.h>
#include <ArduinoJson.h>
#include <cstring>

static Preferences prefs;

// Ultimo JSON gravado na flash. Evita regravar a NVS quando nada mudou
// (ex.: config retida reentregue a cada reconexao MQTT, eco da propria publicacao).
static String ultimoJsonSalvo;

void salvarConfigLocal(const PhotoperiodConfig &cfg) {
  JsonDocument doc;
  configParaJson(cfg, doc);

  String jsonStr;
  serializeJson(doc, jsonStr);

  if (jsonStr == ultimoJsonSalvo) {
    return; // Sem alteracoes: poupa ciclos de escrita da flash
  }

  prefs.begin("aquario", false);
  if (prefs.isKey("cfg")) {
    prefs.remove("cfg");
  }
  prefs.putString("cfg_json", jsonStr);
  prefs.end();

  ultimoJsonSalvo = jsonStr;
  webLog("[NVS] Configuracao salva na Flash.");
}

void carregarConfigLocal(PhotoperiodConfig &cfg) {
  PhotoperiodConfig padrao;
  cfg = padrao;

  JsonDocument docPadrao;
  configParaJson(padrao, docPadrao);

  prefs.begin("aquario", true);
  bool temBinarioLegado = prefs.isKey("cfg");
  String salvoRaw = prefs.getString("cfg_json", "");
  prefs.end();

  if (salvoRaw.length() == 0) {
    webLog(temBinarioLegado
      ? "[NVS] Migrando esquema antigo para JSON com campos padrao..."
      : "[NVS] Nenhuma config salva. Gravando valores padrao...");
    salvarConfigLocal(cfg);
    return;
  }

  JsonDocument docSalvo;
  if (deserializeJson(docSalvo, salvoRaw) != DeserializationError::Ok) {
    webLog("[NVS] JSON corrompido. Restaurando padrao...");
    salvarConfigLocal(cfg);
    return;
  }

  ultimoJsonSalvo = salvoRaw;

  JsonObjectConst objSalvo = docSalvo.as<JsonObjectConst>();
  JsonObjectConst objPadrao = docPadrao.as<JsonObjectConst>();

  int adicionados = 0;
  int removidos = 0;

  for (JsonPairConst kv : objPadrao) {
    if (objSalvo[kv.key()].isNull()) {
      adicionados++;
      webLogf("[NVS DIFF] + Campo novo adicionado com padrao: %s", kv.key().c_str());
    }
  }

  for (JsonPairConst kv : objSalvo) {
    if (objPadrao[kv.key()].isNull()) {
      removidos++;
      webLogf("[NVS DIFF] - Campo obsoleto removido: %s", kv.key().c_str());
    }
  }

  aplicarJsonNaConfig(objSalvo, cfg);

  // salvarConfigLocal so grava se o JSON normalizado for diferente do salvo
  // (campos novos/obsoletos, cor legada #RRGGBB, valores fora da faixa, binario legado).
  if (temBinarioLegado) ultimoJsonSalvo = "";
  salvarConfigLocal(cfg);

  if (adicionados || removidos) {
    webLogf("[NVS] Reconciliacao concluida (+%d / -%d).", adicionados, removidos);
  } else {
    webLog("[NVS] Config carregada.");
  }
}
