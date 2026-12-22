#pragma once
#include <ArduinoJson.h>
#include "config.h"

// Normaliza #RRGGBB para #RRGGBB00 e aceita #RRGGBBAA.
// O byte AA e o canal W (branco), nunca transparencia.
bool normalizarCorPlato(const char* origem, char destino[10]);

// Converte #RRGGBB ou #RRGGBBAA (AA = canal W) em ColorRGBW. false se inválido.
bool lerCorHexRGBW(const char* hex, ColorRGBW& saida);

// Serializa todos os campos da config para o JSON.
void configParaJson(const PhotoperiodConfig& cfg, JsonDocument& doc);

// Aplica apenas os campos presentes no JSON, com validacao de faixa.
// Valores fora da faixa sao limitados (clamp); tipos invalidos sao ignorados.
void aplicarJsonNaConfig(JsonObjectConst obj, PhotoperiodConfig& cfg);

// Verifica se um minuto do dia esta na janela [inicio, fim), tratando
// janelas que cruzam a meia-noite. Valores fora de 0..1439 sao normalizados.
bool minutoNaJanela(int minuto, int inicio, int fim);
