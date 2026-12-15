#include "pn532_i2c.h"

#include "pins.h"

#include <Arduino.h>
#include <Wire.h>
#include <string.h>

static bool hazir = false;

static const uint8_t PN532_ACK[6] = {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00};

static void uyandir() {
  Wire.beginTransmission(PN532_ADRES);
  for (int i = 0; i < 8; i++) Wire.write((uint8_t)0x00);
  Wire.endTransmission();
  delay(10);
}

static bool hazirMi(uint16_t zamanAsimiMs) {
  uint32_t son = millis() + zamanAsimiMs;
  while ((int32_t)(son - millis()) > 0) {
    if (Wire.requestFrom((uint8_t)PN532_ADRES, (uint8_t)1) == 1) {
      int st = Wire.read();
      if (st == 0x01) return true;
    }
    delay(2);
  }
  return false;
}

static bool yolla(const uint8_t *veri, uint8_t n) {
  if (!veri || n == 0 || n > 32) return false;
  uint8_t uzunluk = (uint8_t)(n + 1);
  uint8_t toplam = 0xD4;
  Wire.beginTransmission(PN532_ADRES);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)0x00);
  Wire.write((uint8_t)0xFF);
  Wire.write(uzunluk);
  Wire.write((uint8_t)(~uzunluk + 1));
  Wire.write((uint8_t)0xD4);
  for (uint8_t i = 0; i < n; i++) {
    Wire.write(veri[i]);
    toplam = (uint8_t)(toplam + veri[i]);
  }
  Wire.write((uint8_t)(~toplam + 1));
  Wire.write((uint8_t)0x00);
  return Wire.endTransmission() == 0;
}

static int okuHam(uint8_t *buf, uint8_t n) {
  int gelen = Wire.requestFrom((uint8_t)PN532_ADRES, (uint8_t)(n + 1));
  if (gelen < 2) return -1;
  int st = Wire.read();
  if (st != 0x01) return -1;
  int i = 0;
  while (Wire.available() && i < n) buf[i++] = (uint8_t)Wire.read();
  return i;
}

static bool cerceveCoz(const uint8_t *ham, int hamN, uint8_t *pd, uint8_t *pdN) {
  if (!ham || hamN < 7 || !pd || !pdN) return false;
  int i = 0;
  for (; i + 6 < hamN; i++) {
    if (ham[i] == 0x00 && ham[i + 1] == 0x00 && ham[i + 2] == 0xFF) break;
  }
  if (i + 6 >= hamN) return false;
  uint8_t len = ham[i + 3];
  uint8_t lcs = ham[i + 4];
  if ((uint8_t)(len + lcs) != 0) return false;
  if (len < 2 || i + 5 + len >= hamN) return false;
  if (ham[i + 5] != 0xD5) return false;
  uint8_t toplam = 0xD5;
  for (uint8_t k = 1; k < len; k++) toplam = (uint8_t)(toplam + ham[i + 5 + k]);
  uint8_t dcs = ham[i + 5 + len];
  if ((uint8_t)(toplam + dcs) != 0) return false;
  uint8_t govde = (uint8_t)(len - 1);
  if (govde > *pdN) return false;
  memcpy(pd, ham + i + 6, govde);
  *pdN = govde;
  return true;
}

static bool komut(const uint8_t *veri, uint8_t n, uint8_t *pd, uint8_t *pdN,
                  uint16_t zamanAsimiMs) {
  if (!yolla(veri, n)) return false;
  if (!hazirMi(zamanAsimiMs)) return false;
  uint8_t ack[6];
  if (okuHam(ack, 6) != 6 || memcmp(ack, PN532_ACK, 6) != 0) return false;
  if (!hazirMi(zamanAsimiMs)) return false;
  uint8_t ham[40];
  int hamN = okuHam(ham, sizeof ham);
  if (hamN < 7) return false;
  return cerceveCoz(ham, hamN, pd, pdN);
}

bool pn532Hazir() { return hazir; }

void pn532Birak() { hazir = false; }

bool pn532Baslat() {
  if (hazir) return true;
  Wire.begin(I2C_SDA, I2C_SCL, PN532_I2C_HZ);
  Wire.setTimeOut(40);
  Wire.setClock(PN532_I2C_HZ);
  uyandir();

  uint8_t fwKomut[] = {0x02};
  uint8_t pd[16];
  uint8_t pdN = sizeof pd;
  if (!komut(fwKomut, 1, pd, &pdN, 150) || pdN < 2 || pd[0] != 0x03) {
    hazir = false;
    return false;
  }

  uint8_t sam[] = {0x14, 0x01, 0x14, 0x00};
  pdN = sizeof pd;
  if (!komut(sam, sizeof sam, pd, &pdN, 150) || pdN < 1 || pd[0] != 0x15) {
    hazir = false;
    return false;
  }

  // Pasif deneme sayisi 1: kart yokken InList uzun sure kilitlenmesin.
  uint8_t rf[] = {0x32, 0x05, 0x00, 0x00, 0x01};
  pdN = sizeof pd;
  if (!komut(rf, sizeof rf, pd, &pdN, 150) || pdN < 1 || pd[0] != 0x33) {
    hazir = false;
    return false;
  }

  hazir = true;
  return true;
}

PnDurum pn532KartOku(char *uidHex, size_t n) {
  if (!hazir || !uidHex || n < 9) return PnDurum::Hata;
  uidHex[0] = 0;
  uint8_t kom[] = {0x4A, 0x01, 0x00};
  uint8_t pd[32];
  uint8_t pdN = sizeof pd;
  if (!komut(kom, sizeof kom, pd, &pdN, 250)) return PnDurum::Hata;
  if (pdN < 2 || pd[0] != 0x4B) return PnDurum::Hata;
  if (pd[1] == 0) return PnDurum::Yok;
  if (pdN < 7) return PnDurum::Hata;
  uint8_t idN = pd[6];
  if (idN < 4 || idN > 10 || pdN < (uint8_t)(7 + idN)) return PnDurum::Hata;
  if (n < (size_t)idN * 2 + 1) return PnDurum::Hata;
  static const char *hex = "0123456789ABCDEF";
  for (uint8_t i = 0; i < idN; i++) {
    uidHex[i * 2] = hex[pd[7 + i] >> 4];
    uidHex[i * 2 + 1] = hex[pd[7 + i] & 0x0F];
  }
  uidHex[idN * 2] = 0;
  return PnDurum::Kart;
}
