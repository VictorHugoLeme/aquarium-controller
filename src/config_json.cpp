#include "config_json.h"
#include <cstring>

static const int MINUTOS_DIA = 24 * 60;

static bool ehHexadecimal(char c) {
  return (c >= '0' && c <= '9') ||
         (c >= 'a' && c <= 'f') ||
         (c >= 'A' && c <= 'F');
}

bool normalizarCorPlato(const char* origem, char destino[10]) {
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
  }
  destino[9] = '\0';
  return true;
}

static uint8_t hexNibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return c - 'A' + 10;
}

bool lerCorHexRGBW(const char* hex, ColorRGBW& saida) {
  char norm[10];
  if (!normalizarCorPlato(hex, norm)) return false;
  auto byteEm = [&](int i) { return (uint8_t)((hexNibble(norm[i]) << 4) | hexNibble(norm[i + 1])); };
  saida = {byteEm(1), byteEm(3), byteEm(5), byteEm(7)};
  return true;
}

void configParaJson(const PhotoperiodConfig& cfg, JsonDocument& doc) {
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

static void lerInt(JsonObjectConst obj, const char* chave, int& destino, int minV, int maxV) {
  JsonVariantConst v = obj[chave];
  if (v.is<int>()) destino = constrain(v.as<int>(), minV, maxV);
}

static void lerFloat(JsonObjectConst obj, const char* chave, float& destino, float minV, float maxV) {
  JsonVariantConst v = obj[chave];
  if (v.is<float>()) {
    float f = v.as<float>();
    if (!isnan(f)) destino = constrain(f, minV, maxV);
  }
}

static void lerBool(JsonObjectConst obj, const char* chave, bool& destino) {
  JsonVariantConst v = obj[chave];
  if (v.is<bool>()) destino = v.as<bool>();
}

void aplicarJsonNaConfig(JsonObjectConst obj, PhotoperiodConfig& cfg) {
  lerBool(obj, "autoLuz", cfg.autoLuz);
  lerBool(obj, "nuvensAuto", cfg.nuvensAuto);
  lerInt(obj, "maxBrilho", cfg.maxBrilho, 0, 100);

  if (obj["corPlato"].is<const char*>()) {
    char corNormalizada[10];
    if (normalizarCorPlato(obj["corPlato"].as<const char*>(), corNormalizada)) {
      memcpy(cfg.corPlato, corNormalizada, sizeof(cfg.corPlato));
    }
  }

  lerInt(obj, "minInicioPlato", cfg.minInicioPlato, 0, MINUTOS_DIA - 1);
  lerInt(obj, "minFimPlato", cfg.minFimPlato, 0, MINUTOS_DIA - 1);
  lerInt(obj, "duracaoFadeIn", cfg.duracaoFadeIn, 1, 6 * 60);
  lerInt(obj, "duracaoFadeOut", cfg.duracaoFadeOut, 1, 6 * 60);
  lerInt(obj, "minFimNoturno", cfg.minFimNoturno, 0, MINUTOS_DIA - 1);
  lerInt(obj, "brilhoNoturno", cfg.brilhoNoturno, 0, 100);
  lerBool(obj, "co2Auto", cfg.co2Auto);
  lerInt(obj, "co2AntecipacaoMin", cfg.co2AntecipacaoMin, 0, 6 * 60);
  lerInt(obj, "co2DesligarAntesMin", cfg.co2DesligarAntesMin, 0, 6 * 60);
  lerFloat(obj, "tempAlvo", cfg.tempAlvo, 15.0f, 32.0f);
  lerFloat(obj, "histerese", cfg.histerese, 0.1f, 3.0f);
}

bool minutoNaJanela(int minuto, int inicio, int fim) {
  auto norm = [](int m) { return ((m % MINUTOS_DIA) + MINUTOS_DIA) % MINUTOS_DIA; };
  minuto = norm(minuto);
  inicio = norm(inicio);
  fim = norm(fim);
  if (inicio == fim) return false;
  if (inicio < fim) return minuto >= inicio && minuto < fim;
  return minuto >= inicio || minuto < fim; // janela cruza a meia-noite
}
