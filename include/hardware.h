#pragma once
#include "config.h"

void initHardware();
int obterMinutoDoDiaRTC();
float lerTemperaturaAgua();
void lerChavesFisicas(SystemState& state);
void atualizarReles(const SystemState& state);
void verificarBotaoExterno(SystemState& state);
void atualizarDisplayLCD(const SystemState& state, bool blynkOnline);
void iniciarNTP();
bool sincronizarRTCComNTP();