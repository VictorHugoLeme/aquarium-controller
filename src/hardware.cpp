#include "hardware.h"
#include <Wire.h>
#include <RTClib.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <time.h>
#include "serial_web.h"

#if USAR_DISPLAY_LCD
  #include <LiquidCrystal_I2C.h>
  static LiquidCrystal_I2C lcd(0x27, 16, 2);
#endif

static RTC_DS3231 rtc;
static OneWire oneWire(PIN_DS18B20);
static DallasTemperature sensors(&oneWire);

static int telaLcd = 0;
static unsigned long btnPressStart = 0;
static bool btnPressed = false;


static const float TEMP_BRUTA_MIN = -2.0f; // Leitura bruta no ponto de 0,0 °C
static const float TEMP_REAL_MIN  =  0.0f; // Temperatura real de referência (gelo derretendo)
static const float TEMP_BRUTA_MAX = 33.2f; // Leitura bruta no ponto sublingual
static const float TEMP_REAL_MAX  = 36.7f; // Temperatura real de referência
static const float OFFSET_CALIBRACAO_TEMP = 0.0f; // Ajuste fino extra opcional em °C

void iniciarNTP() {
  // Fuso de Brasilia (UTC-3, sem horario de verao). O SNTP roda em segundo plano
  // e ressincroniza o relogio do sistema sozinho; nao bloqueia o loop.
  configTime(-3 * 3600, 0, "pool.ntp.org", "a.st1.ntp.br", "time.nist.gov");
}

bool sincronizarRTCComNTP() {
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 0)) return false;   // timeout 0: nao bloqueia
  if (timeinfo.tm_year + 1900 < 2024) return false; // relogio do sistema ainda nao sincronizado

  rtc.adjust(DateTime(
    timeinfo.tm_year + 1900,
    timeinfo.tm_mon + 1,
    timeinfo.tm_mday,
    timeinfo.tm_hour,
    timeinfo.tm_min,
    timeinfo.tm_sec
  ));
  webLogf("[NTP] RTC DS3231 sincronizado: %02d:%02d:%02d",
          timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  return true;
}

void initHardware() {
  // Reles ativos em LOW. Escreve o nivel ANTES do pinMode para nao haver pulso
  // LOW no boot. Todos iniciam soltos (HIGH): aquecedor/CO2/chiller desligados e
  // filtro LIGADO (contato NC fechado = fail-safe).
  const uint8_t reles[] = {PIN_REL_AQUECEDOR, PIN_REL_FILTRO, PIN_REL_CO2, PIN_REL_CHILLER};
  for (uint8_t pino : reles) {
    digitalWrite(pino, HIGH);
    pinMode(pino, OUTPUT);
  }

  pinMode(PIN_SW_AQUECEDOR, INPUT_PULLUP);
  pinMode(PIN_SW_FILTRO,    INPUT_PULLUP);
  pinMode(PIN_SW_CO2,       INPUT_PULLUP);
  pinMode(PIN_SW_CHILLER,   INPUT_PULLUP);
  pinMode(PIN_BOTAO_EXT,    INPUT_PULLUP);

  Wire.begin(I2C_SDA, I2C_SCL);

  

  #if USAR_DISPLAY_LCD
    lcd.init();
    lcd.backlight();
    lcd.setCursor(0, 0);
    lcd.print("Aquario ESP32");
    lcd.setCursor(0, 1);
    lcd.print("Conectando...");
  #endif

  if (!rtc.begin(&Wire)) {
    webLog("[ERRO] RTC DS3231 nao encontrado no I2C (16/18)!");
  } else if (rtc.lostPower()) {
    webLog("[AVISO] RTC perdeu energia, ajustando para hora da compilacao.");
    rtc.adjust(DateTime(F(__DATE__), F(__TIME__)));
  }

  sensors.begin();
  sensors.setWaitForConversion(false); // Leitura assíncrona (não trava o loop por 750ms)
  sensors.requestTemperatures();
}

int obterMinutoDoDiaRTC() {
  DateTime now = rtc.now();
  return now.hour() * 60 + now.minute();
}

static float calibrarTemperaturaDS18B20(float leituraBruta) {
  const float faixaBruta = TEMP_BRUTA_MAX - TEMP_BRUTA_MIN;
  const float faixaReal  = TEMP_REAL_MAX - TEMP_REAL_MIN;
  if (faixaBruta == 0.0f) return leituraBruta + OFFSET_CALIBRACAO_TEMP;

  float calibrada = TEMP_REAL_MIN +
    ((leituraBruta - TEMP_BRUTA_MIN) * faixaReal) / faixaBruta;
  return calibrada + OFFSET_CALIBRACAO_TEMP;
}

float lerTemperaturaAgua() {
  float leitura = sensors.getTempCByIndex(0);
  sensors.requestTemperatures();

  if (leitura == DEVICE_DISCONNECTED_C || leitura <= -50.0f || leitura >= 85.0f) {
    return NAN;
  }

  return calibrarTemperaturaDS18B20(leitura);
}


void lerChavesFisicas(SystemState& state) {
  state.swAquecedorAuto = (digitalRead(PIN_SW_AQUECEDOR) == LOW);
  state.swFiltroAuto    = (digitalRead(PIN_SW_FILTRO) == LOW);
  state.swCo2Auto       = (digitalRead(PIN_SW_CO2) == LOW);
  state.swChillerAuto   = (digitalRead(PIN_SW_CHILLER) == LOW);
}

static void acionarReleSuave(uint8_t pino, bool ligar) {
  uint8_t nivelAlvo = ligar ? LOW : HIGH;
  if (digitalRead(pino) != nivelAlvo) {
    digitalWrite(pino, nivelAlvo);
    if (ligar) delay(50);
  }
}

void atualizarReles(const SystemState& state) {
  bool ligarAquecedor = state.swAquecedorAuto && state.estadoAquecedor;
  bool ligarChiller   = state.swChillerAuto && state.estadoChiller;

  // Última barreira: nunca energiza aquecedor e chiller juntos
  if (ligarAquecedor && ligarChiller) {
    ligarAquecedor = false;
    ligarChiller = false;
  }

  // Desliga antes de ligar: na troca aquecedor <-> chiller, um solta antes do outro armar
  if (!ligarAquecedor) acionarReleSuave(PIN_REL_AQUECEDOR, false);
  if (!ligarChiller)   acionarReleSuave(PIN_REL_CHILLER, false);
  if (ligarAquecedor)  acionarReleSuave(PIN_REL_AQUECEDOR, true);
  if (ligarChiller)    acionarReleSuave(PIN_REL_CHILLER, true);

  // Filtro no contato NC (fail-safe: sem energia no ESP, filtro ligado).
  // Rele energizado = filtro DESLIGADO. Chave fisica em OFF forca o filtro desligado;
  // chave em ON deixa o ESP controlar.
  bool filtroDeveDesligar = !state.swFiltroAuto || !state.estadoFiltro;
  acionarReleSuave(PIN_REL_FILTRO, filtroDeveDesligar);
  acionarReleSuave(PIN_REL_CO2,       state.swCo2Auto && state.estadoCo2);
}

void verificarBotaoExterno(SystemState& state) {
  bool leitura = (digitalRead(PIN_BOTAO_EXT) == LOW);

  if (leitura && !btnPressed) {
    btnPressed = true;
    btnPressStart = millis();
  } else if (!leitura && btnPressed) {
    unsigned long duracao = millis() - btnPressStart;
    btnPressed = false;

    if (duracao >= 1500) {
      state.feedModeActive = !state.feedModeActive;
      state.feedModeStart = millis();
    } else if (duracao >= 50) {
      telaLcd = (telaLcd + 1) % 2;
    }
  }
}

void atualizarDisplayLCD(const SystemState& state, bool blynkOnline) {
  #if USAR_DISPLAY_LCD
    DateTime now = rtc.now();
    lcd.setCursor(0, 0);
    char linha0[17];
    snprintf(linha0, sizeof(linha0), "%02d:%02d  %4.1fC %3d%%",
             now.hour(), now.minute(), state.tempAtual, state.brilhoAtual);
    lcd.print(linha0);

    lcd.setCursor(0, 1);
    char linha1[17];
    if (state.feedModeActive) {
      snprintf(linha1, sizeof(linha1), "MODO ALIMENTACAO");
    } else if (telaLcd == 0) {
      snprintf(linha1, sizeof(linha1), "AQ:%d FI:%d CO:%d CH:%d",
               (state.swAquecedorAuto && state.estadoAquecedor),
               (state.swFiltroAuto && state.estadoFiltro),
               (state.swCo2Auto && state.estadoCo2),
               (state.swChillerAuto && state.estadoChiller));
    } else {
      snprintf(linha1, sizeof(linha1), "SW:%d%d%d%d %s",
               state.swAquecedorAuto, state.swFiltroAuto,
               state.swCo2Auto, state.swChillerAuto,
               blynkOnline ? "ONLINE" : "LOCAL ");
    }
    lcd.print(linha1);
  #endif
}