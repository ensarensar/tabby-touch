#include "buzzer.h"

#include "pins.h"

#include <Arduino.h>
#include <esp_arduino_version.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

// Tecrit pdks_ses ile ayni amfi: 2400 Hz, 8 bit, doluluk 48/255.
// Kisa 80 ms. Iki kisa: 80 + 70 ara + 80. Uzun tek ton 700 ms.
// Desen ayri gorevde ilerler. Ana dongu sicil/kart cevabini beklerken
// veya ekran cizerken bip yarida kesilmesin.

static const uint32_t BIP_HZ = 2400;
static const uint8_t SES_DUTY = 48;
static const uint8_t SES_COZ = 8;
static const uint16_t KISA_MS = 80;
static const uint16_t ARA_MS = 70;
static const uint16_t UZUN_MS = 700;

struct Adim {
  uint16_t ms;
  bool acik;
};

static Adim adim[3];
static uint8_t adimN = 0;
static uint8_t adimI = 0;
static uint32_t adimSon = 0;
static bool caliyor = false;
static bool kurulu = false;
static bool yeni = false;
static bool kuyrukVar = false;
static Bip istenen = Bip::Kisa;
static Bip kuyrukta = Bip::Kisa;
static SemaphoreHandle_t kilit = nullptr;
static TaskHandle_t gorev = nullptr;

static void tonAc(bool acik) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  if (!kurulu) {
    if (!ledcAttach((uint8_t)HOPARLOR_PIN, BIP_HZ, SES_COZ)) return;
    kurulu = true;
  }
  ledcWrite((uint8_t)HOPARLOR_PIN, acik ? SES_DUTY : 0);
#else
  if (!kurulu) {
    ledcSetup(4, BIP_HZ, SES_COZ);
    ledcAttachPin(HOPARLOR_PIN, 4);
    kurulu = true;
  }
  ledcWrite(4, acik ? SES_DUTY : 0);
#endif
}

static void tonKapat() {
  if (kurulu) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
    ledcWrite((uint8_t)HOPARLOR_PIN, 0);
    ledcDetach((uint8_t)HOPARLOR_PIN);
#else
    ledcWrite(4, 0);
    ledcDetachPin(HOPARLOR_PIN);
#endif
    kurulu = false;
  }
  pinMode(HOPARLOR_PIN, OUTPUT);
  digitalWrite(HOPARLOR_PIN, LOW);
}

static void desenKur(Bip tur) {
  tonKapat();
  adimN = 0;
  if (tur == Bip::Kisa) {
    adim[0] = {KISA_MS, true};
    adimN = 1;
  } else if (tur == Bip::Cift) {
    adim[0] = {KISA_MS, true};
    adim[1] = {ARA_MS, false};
    adim[2] = {KISA_MS, true};
    adimN = 3;
  } else {
    adim[0] = {UZUN_MS, true};
    adimN = 1;
  }
  adimI = 0;
  caliyor = adimN > 0;
  adimSon = millis();
  if (caliyor) tonAc(adim[0].acik);
}

static void ilerlet() {
  if (!caliyor || adimN == 0) return;
  if ((int32_t)(millis() - adimSon) < (int32_t)adim[adimI].ms) return;
  adimI++;
  adimSon = millis();
  if (adimI >= adimN) {
    caliyor = false;
    tonKapat();
    return;
  }
  tonAc(adim[adimI].acik);
}

static void buzzerGorev(void *) {
  for (;;) {
    bool basla = false;
    Bip tur = Bip::Kisa;
    if (kilit && xSemaphoreTake(kilit, pdMS_TO_TICKS(10)) == pdTRUE) {
      if (yeni) {
        tur = istenen;
        yeni = false;
        basla = true;
      } else if (!caliyor && kuyrukVar) {
        tur = kuyrukta;
        kuyrukVar = false;
        basla = true;
      }
      xSemaphoreGive(kilit);
    }
    if (basla) desenKur(tur);
    else ilerlet();
    vTaskDelay(pdMS_TO_TICKS(10));
  }
}

void buzzerKur() {
  pinMode(HOPARLOR_PIN, OUTPUT);
  digitalWrite(HOPARLOR_PIN, LOW);
  caliyor = false;
  adimN = 0;
  if (!kilit) kilit = xSemaphoreCreateMutex();
  if (!gorev && kilit) {
    xTaskCreatePinnedToCore(buzzerGorev, "bip", 3072, nullptr, 2, &gorev, 1);
  }
}

void buzzerCal(Bip tur) {
  if (!kilit) buzzerKur();
  if (!kilit) return;
  if (xSemaphoreTake(kilit, pdMS_TO_TICKS(50)) != pdTRUE) return;
  istenen = tur;
  yeni = true;
  kuyrukVar = false;
  xSemaphoreGive(kilit);
}

void buzzerEkle(Bip tur) {
  if (!kilit) buzzerKur();
  if (!kilit) return;
  if (xSemaphoreTake(kilit, pdMS_TO_TICKS(50)) != pdTRUE) return;
  if (caliyor || yeni) {
    kuyrukta = tur;
    kuyrukVar = true;
  } else {
    istenen = tur;
    yeni = true;
  }
  xSemaphoreGive(kilit);
}

void buzzerDongu() {}
