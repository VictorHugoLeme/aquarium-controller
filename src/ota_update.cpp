#include "ota_update.h"
#include "secrets.h"
#include <Arduino.h>
#include <WiFi.h>
#include <ArduinoOTA.h>

#ifndef OTA_PASSWORD
  #define OTA_PASSWORD "SENHA_OTA_AQUARIO"
#endif

static bool otaInicializado = false;

void iniciarOTA(const char* hostname) {
  if (otaInicializado || WiFi.status() != WL_CONNECTED) {
    return;
  }

  ArduinoOTA.setHostname(hostname);
  ArduinoOTA.setPort(3232);
  ArduinoOTA.setPassword(OTA_PASSWORD);

  ArduinoOTA.onStart([]() {
    String tipo = (ArduinoOTA.getCommand() == U_FLASH) ? "Firmware" : "Filesystem";
    Serial.println("\n[OTA] Iniciando atualizacao (" + tipo + ")...");
  });

  ArduinoOTA.onEnd([]() {
    Serial.println("\n[OTA] Atualizacao concluida! Reiniciando ESP32...");
  });

  ArduinoOTA.onProgress([](unsigned int progress, unsigned int total) {
    Serial.printf("[OTA] Progresso: %u%%\r", (progress * 100U) / total);
  });

  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("\n[OTA ERRO] Codigo: %u\n", error);
  });

  ArduinoOTA.begin();
  otaInicializado = true;
  Serial.print("[OTA] Pronto para receber updates em ");
  Serial.println(WiFi.localIP());
}

void processarOTA() {
  if (WiFi.status() == WL_CONNECTED) {
    if (!otaInicializado) {
      iniciarOTA();
    }
    ArduinoOTA.handle();
  }
}