#include "buzzer.h"

#include "pins.h"

#include <Arduino.h>
#include <esp_arduino_version.h>

// Deneme skeçi ile ayni surus: ledcAttach(26, 2400, 8), doluluk 128/255.
// 1.3.3 kanalı bir kez, Wi-Fi'den once bagliyordu. ledcWrite pin LEDC'de
// degilse false doner ve ses cikmaz; kod bir daha baglamiyordu. Her acik
// adimda kanal birakilip yeniden baglanir. Susma duty 0, pinMode yok.

static const uint32_t BIP_HZ = 2400;
static const uint32_t SES_DUTY = 128;
static const uint8_t SES_COZ = 8;
static const uint16_t TON_MS = 500;
static const uint16_t ARA_MS = 100;
static const uint16_t UZUN_MS = 1500;

struct Adim {
  uint16_t ms;
  bool acik;
};

static Adim adim[3];
static uint8_t adimN = 0;
static uint8_t adimI = 0;
static uint32_t adimSon = 0;
static bool caliyor = false;
static bool bagli = false;
static bool kuyrukVar = false;
static Bip kuyrukta = Bip::Kisa;

static void tonYaz(uint32_t duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  if (duty == 0) {
    if (bagli) ledcWrite((uint8_t)HOPARLOR_PIN, 0);
    return;
  }
  if (bagli) ledcDetach((uint8_t)HOPARLOR_PIN);
  bagli = false;
  if (!ledcAttach((uint8_t)HOPARLOR_PIN, BIP_HZ, SES_COZ)) return;
  bagli = true;
  ledcWrite((uint8_t)HOPARLOR_PIN, duty);
#else
  if (!bagli) {
    ledcSetup(4, BIP_HZ, SES_COZ);
    ledcAttachPin(HOPARLOR_PIN, 4);
    bagli = true;
  }
  ledcWrite(4, duty);
#endif
}

static void desenKur(Bip tur) {
  adimN = 0;
  if (tur == Bip::Kisa) {
    adim[0] = {TON_MS, true};
    adimN = 1;
  } else if (tur == Bip::Cift) {
    adim[0] = {TON_MS, true};
    adim[1] = {ARA_MS, false};
    adim[2] = {TON_MS, true};
    adimN = 3;
  } else {
    adim[0] = {UZUN_MS, true};
    adimN = 1;
  }
  adimI = 0;
  caliyor = true;
  kuyrukVar = false;
  adimSon = millis();
  tonYaz(SES_DUTY);
}

void buzzerKur() {
  caliyor = false;
  adimN = 0;
  kuyrukVar = false;
  bagli = false;
}

void buzzerCal(Bip tur) { desenKur(tur); }

void buzzerEkle(Bip tur) {
  if (caliyor) {
    kuyrukta = tur;
    kuyrukVar = true;
    return;
  }
  desenKur(tur);
}

void buzzerDongu() {
  if (!caliyor || adimN == 0) return;
  if ((int32_t)(millis() - adimSon) < (int32_t)adim[adimI].ms) return;
  adimI++;
  adimSon = millis();
  if (adimI >= adimN) {
    caliyor = false;
    tonYaz(0);
    if (kuyrukVar) {
      Bip siradaki = kuyrukta;
      kuyrukVar = false;
      desenKur(siradaki);
    }
    return;
  }
  tonYaz(adim[adimI].acik ? SES_DUTY : 0);
}
