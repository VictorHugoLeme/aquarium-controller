#pragma once
#include "config.h"

class LightingEngine {
public:
  void begin();

  void setModo(ModoIluminacao novoModo);
  ModoIluminacao getModo() const { return _modo; }
  void setDirecaoSolar(DirecaoSolar dir) { _direcao = dir; }
  // Demo rápida: acelera também o ciclo das nuvens
  void setModoDemo(bool ativo) { _modoDemo = ativo; }

  void ativarCenaManual(uint8_t brilho, const char* corHex = nullptr);
  void ativarCenaSpot(float centroX, float largura, uint8_t brilhoSpot, uint8_t brilhoFundo = 0, const char* corHex = nullptr);
  bool ativarCenaPorNome(const char* nome);
  // Copia, ordena e ativa o gradiente. Retorna false (sem mudar a cena) se
  // houver menos de GRADIENTE_MIN_STOPS paradas.
  bool ativarCenaGradiente(const GradientStop* stops, uint8_t n, uint8_t brilho);

  int update(float minuteOfDay, const PhotoperiodConfig& cfg, bool luzManualLigada);

private:
  ModoIluminacao _modo = LUZ_CIRCADIANO;
  DirecaoSolar _direcao = ESQUERDA_PARA_DIREITA;
  ManualSceneConfig _manualCfg;
  SpotSceneConfig _spotCfg;
  GradientSceneConfig _gradCfg;
  ColorRGBW _corPlato = {0, 0, 0, 0};
  bool _modoDemo = false;

  float _posicoesX[NUM_LEDS];
  uint8_t _tabelaGama[256];

  unsigned long _ultimoRaioMs = 0;
  unsigned long _proximoRaioIntervalo = 4000;
  float _raioCentroX = 0.5f;
  uint8_t _raioIntensidade = 0;

  float posicaoFisicaX(int indice);
  uint8_t aplicarGama(float valor0a255);
  float smoothstep(float t);
  ColorRGBW lerpColor(ColorRGBW a, ColorRGBW b, float t);
  ColorRGBW corPorTemperatura(float tempNorm);
  float calcularAtrasoDirecional(float x, uint16_t duracao);

  void aplicarModuladorNuvens(float x, float minAtual, const PhotoperiodConfig& cfg, ColorRGBW& cor, float& brilho);
  void calcularPixelCircadiano(float minAtual, float x, const PhotoperiodConfig& cfg, ColorRGBW& corAlvo, float& brilhoAlvo);
  void calcularPixelSpot(float x, ColorRGBW& corAlvo, float& brilhoAlvo);
  void calcularPixelNuvens(float x, const PhotoperiodConfig& cfg, ColorRGBW& corAlvo, float& brilhoAlvo);
  void calcularPixelManutencao(ColorRGBW& corAlvo, float& brilhoAlvo);
  void calcularPixelTempestade(float x, ColorRGBW& corAlvo, float& brilhoAlvo);
};