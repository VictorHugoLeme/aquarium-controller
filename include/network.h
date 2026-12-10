#pragma once
#include "config.h"
#include "lighting.h"

typedef void (*ForceUpdateCallback)();

void initNetwork(
  PhotoperiodConfig* cfgPtr,
  SystemState* statePtr,
  LightingEngine* lightingPtr,
  ForceUpdateCallback onForceUpdate
);

void runNetwork();
bool isNetworkConnected();
void enviarTelemetriaBlynk();