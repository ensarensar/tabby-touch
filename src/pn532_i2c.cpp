#include "pn532_i2c.h"

#include "pins.h"

#include <Arduino.h>
#include <driver/gpio.h>
#include <esp_arduino_version.h>
#include <esp_err.h>
#include <stdio.h>
#include <string.h>

#if ESP_ARDUINO_VERSION >= ESP_ARDUINO_VERSION_VAL(3, 0, 0)
#define PN532_I2C_V3 1
#include <driver/i2c_master.h>
#else
#define PN532_I2C_V3 0
#include <driver/i2c.h>
#endif

// tabby-tecrit pn532_i2c.cpp ile ayni veriyolu.
// ESP32 I2C_TIME_OUT 20 bit, APB 80 MHz: tavan yaklasik 13 ms.
// 12 ms, PN532 esnetmesini alir. Arduino-ESP32 3.3 Wire scl_wait_us = 0
// birakir; donanim varsayilani yaklasik 100 us oldugu icin GetFirmwareVersion
// SCL esnetirken kesilir.
// Serial.printf UART acilmadan TX'e cikmaz. Serial.begin cagrilmaz (IO1 role).

static const uint32_t SCL_WAIT_US = 12000;
static const int SCL_TIMEOUT_APB = 960000;
static const int XFER_MS = 150;

static bool sessiz = false;

static void hexYaz(const char *etiket, const uint8_t *b, int n) {
  if (sessiz) return;
  Serial.printf("%s (%d)", etiket, n);
  for (int i = 0; i < n; i++) Serial.printf(" %02X", b[i]);
  Serial.println();
}

static void hexZorla(const char *etiket, const uint8_t *b, int n) {
  bool k = sessiz;
  sessiz = false;
  hexYaz(etiket, b, n);
  sessiz = k;
}

class Pn532 {
 public:
  Pn532(int sda, int scl, uint8_t addr, uint32_t hz)
      : sda_(sda), scl_(scl), addr_(addr), hz_(hz ? hz : 50000), bus_(nullptr),
        dev_(nullptr), bozuk_(false) {}

  bool begin() {
    if (acik()) return true;
#if PN532_I2C_V3
    i2c_master_bus_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.i2c_port = I2C_NUM_0;
    cfg.sda_io_num = (gpio_num_t)sda_;
    cfg.scl_io_num = (gpio_num_t)scl_;
    cfg.clk_source = I2C_CLK_SRC_DEFAULT;
    cfg.glitch_ignore_cnt = 7;
    cfg.flags.enable_internal_pullup = 1;
    i2c_master_bus_handle_t bus = nullptr;
    esp_err_t err = i2c_new_master_bus(&cfg, &bus);
    if (err != ESP_OK) {
      Serial.printf("I2C bus acilamadi: %s\n", esp_err_to_name(err));
      return false;
    }
    i2c_device_config_t devcfg;
    memset(&devcfg, 0, sizeof devcfg);
    devcfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    devcfg.device_address = addr_;
    devcfg.scl_speed_hz = hz_;
    devcfg.scl_wait_us = SCL_WAIT_US;
    i2c_master_dev_handle_t dev = nullptr;
    err = i2c_master_bus_add_device(bus, &devcfg, &dev);
    if (err != ESP_OK) {
      Serial.printf("I2C aygit eklenemedi: %s\n", esp_err_to_name(err));
      i2c_del_master_bus(bus);
      return false;
    }
    bus_ = bus;
    dev_ = dev;
    bozuk_ = false;
    Serial.printf("I2C acildi SDA=%d SCL=%d %lu Hz scl_wait=%lu us\n", sda_, scl_,
                  (unsigned long)hz_, (unsigned long)SCL_WAIT_US);
    return true;
#else
    i2c_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    cfg.mode = I2C_MODE_MASTER;
    cfg.sda_io_num = (gpio_num_t)sda_;
    cfg.scl_io_num = (gpio_num_t)scl_;
    cfg.sda_pullup_en = GPIO_PULLUP_ENABLE;
    cfg.scl_pullup_en = GPIO_PULLUP_ENABLE;
    cfg.master.clk_speed = hz_;
    esp_err_t err = i2c_param_config(I2C_NUM_0, &cfg);
    if (err != ESP_OK) {
      Serial.printf("I2C param: %s\n", esp_err_to_name(err));
      return false;
    }
    err = i2c_driver_install(I2C_NUM_0, I2C_MODE_MASTER, 0, 0, 0);
    if (err != ESP_OK) {
      Serial.printf("I2C surucu: %s\n", esp_err_to_name(err));
      return false;
    }
    err = i2c_set_timeout(I2C_NUM_0, SCL_TIMEOUT_APB);
    if (err != ESP_OK) {
      Serial.printf("I2C timeout: %s\n", esp_err_to_name(err));
      i2c_driver_delete(I2C_NUM_0);
      return false;
    }
    bus_ = (void *)1;
    dev_ = (void *)1;
    bozuk_ = false;
    Serial.printf("I2C legacy SDA=%d SCL=%d %lu Hz timeout=%d apb\n", sda_, scl_,
                  (unsigned long)hz_, SCL_TIMEOUT_APB);
    return true;
#endif
  }

  bool acik() const { return bus_ != nullptr && dev_ != nullptr; }
  bool bozuk() const { return bozuk_; }

  void kurtar() {
    Serial.println("I2C kurtarma: 9 SCL, ayni pinler");
#if PN532_I2C_V3
    if (dev_) {
      i2c_master_bus_rm_device((i2c_master_dev_handle_t)dev_);
      dev_ = nullptr;
    }
    if (bus_) {
      i2c_del_master_bus((i2c_master_bus_handle_t)bus_);
      bus_ = nullptr;
    }
#else
    if (bus_) {
      i2c_driver_delete(I2C_NUM_0);
      bus_ = nullptr;
      dev_ = nullptr;
    }
#endif
    gpio_reset_pin((gpio_num_t)sda_);
    gpio_reset_pin((gpio_num_t)scl_);
    gpio_set_pull_mode((gpio_num_t)sda_, GPIO_PULLUP_ONLY);
    gpio_set_direction((gpio_num_t)sda_, GPIO_MODE_INPUT);
    gpio_set_pull_mode((gpio_num_t)scl_, GPIO_PULLUP_ONLY);
    gpio_set_direction((gpio_num_t)scl_, GPIO_MODE_OUTPUT_OD);
    gpio_set_level((gpio_num_t)scl_, 1);
    delayMicroseconds(8);
    for (int i = 0; i < 9; i++) {
      gpio_set_level((gpio_num_t)scl_, 0);
      delayMicroseconds(8);
      gpio_set_level((gpio_num_t)scl_, 1);
      delayMicroseconds(8);
    }
    gpio_set_direction((gpio_num_t)sda_, GPIO_MODE_OUTPUT_OD);
    gpio_set_level((gpio_num_t)sda_, 0);
    delayMicroseconds(8);
    gpio_set_level((gpio_num_t)scl_, 1);
    delayMicroseconds(8);
    gpio_set_level((gpio_num_t)sda_, 1);
    delayMicroseconds(8);
    gpio_reset_pin((gpio_num_t)sda_);
    gpio_reset_pin((gpio_num_t)scl_);
    delay(10);
    bozuk_ = false;
    begin();
  }

  bool uyandir() {
    if (!bus_) return false;
#if PN532_I2C_V3
    esp_err_t err = i2c_master_probe((i2c_master_bus_handle_t)bus_, addr_, 80);
#else
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if (!cmd) return false;
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (uint8_t)((addr_ << 1) | I2C_MASTER_WRITE), true);
    i2c_master_stop(cmd);
    esp_err_t err = i2c_master_cmd_begin(I2C_NUM_0, cmd, pdMS_TO_TICKS(80));
    i2c_cmd_link_delete(cmd);
#endif
    Serial.printf("uyandir 0x%02X: %s\n", addr_, esp_err_to_name(err));
    if (err == ESP_ERR_TIMEOUT || err == ESP_ERR_INVALID_STATE) bozuk_ = true;
    delay(25);
    return err == ESP_OK;
  }

  bool firmware(uint16_t timeoutMs) {
    uint8_t cmd = 0x02;
    uint8_t pd[8];
    uint8_t n = 0;
    Serial.println("GetFirmwareVersion");
    if (!transact(&cmd, 1, pd, &n, timeoutMs)) return false;
    if (n < 5 || pd[0] != 0x03) {
      hexYaz("firmware govde", pd, n);
      return false;
    }
    return true;
  }

  bool samAyar(uint16_t timeoutMs) {
    uint8_t cmd[4] = {0x14, 0x01, 0x14, 0x01};
    uint8_t pd[8];
    uint8_t n = 0;
    Serial.println("SAMConfiguration");
    if (!transact(cmd, 4, pd, &n, timeoutMs)) return false;
    return n >= 1 && pd[0] == 0x15;
  }

  bool pasifDeneme(uint8_t nTry, uint16_t timeoutMs) {
    uint8_t cmd[5] = {0x32, 0x05, 0xFF, 0x01, nTry};
    uint8_t pd[8];
    uint8_t n = 0;
    Serial.println("RFConfiguration deneme");
    if (!transact(cmd, 5, pd, &n, timeoutMs)) return false;
    return n >= 1 && pd[0] == 0x33;
  }

  PnDurum oku(char *uidHex, size_t uidN, uint16_t timeoutMs) {
    uint8_t cmd[3] = {0x4A, 0x01, 0x00};
    uint8_t pd[48];
    uint8_t n = 0;
    sessiz = true;
    bool ok = transact(cmd, 3, pd, &n, timeoutMs);
    sessiz = false;
    if (!ok) return PnDurum::Hata;
    if (n >= 1 && pd[0] == 0x7F) {
      if (n >= 2 && pd[1] == 0x01) return PnDurum::Yok;
      hexYaz("InList hata", pd, n);
      return PnDurum::Hata;
    }
    if (n < 2 || pd[0] != 0x4B) {
      hexYaz("InList govde", pd, n);
      return PnDurum::Hata;
    }
    if (pd[1] == 0) return PnDurum::Yok;
    if (pd[1] != 1 || n < 7) {
      hexYaz("InList govde", pd, n);
      return PnDurum::Hata;
    }
    uint8_t len = pd[6];
    if (len < 4 || len > 10 || n < (uint8_t)(7 + len)) {
      hexYaz("InList govde", pd, n);
      return PnDurum::Hata;
    }
    if (!uidHex || uidN < (size_t)len * 2 + 1) return PnDurum::Hata;
    static const char *hex = "0123456789ABCDEF";
    for (uint8_t i = 0; i < len; i++) {
      uidHex[i * 2] = hex[pd[7 + i] >> 4];
      uidHex[i * 2 + 1] = hex[pd[7 + i] & 0x0F];
    }
    uidHex[len * 2] = 0;
    hexYaz("InList", pd, n);
    return PnDurum::Kart;
  }

 private:
  bool transact(const uint8_t *cmd, uint8_t cmdLen, uint8_t *pd, uint8_t *pdLen,
                uint16_t timeoutMs) {
    if (bozuk_ || !acik()) return false;
    if (!yaz(cmd, cmdLen)) return false;
    delay(2);
    if (!hazirBekle(timeoutMs)) return false;
    if (!ackOku()) return false;
    delay(2);
    if (!hazirBekle(timeoutMs)) return false;
    return cevapOku(pd, pdLen);
  }

  bool yaz(const uint8_t *data, uint8_t len) {
    if (!dev_ || !data || len == 0 || len > 32) return false;
    uint8_t packet[48];
    int p = 0;
    for (int i = 0; i < 6; i++) packet[p++] = 0x00;
    uint8_t L = (uint8_t)(len + 1);
    packet[p++] = 0x00;
    packet[p++] = 0x00;
    packet[p++] = 0xFF;
    packet[p++] = L;
    packet[p++] = (uint8_t)(~L + 1);
    packet[p++] = 0xD4;
    uint8_t sum = 0xD4;
    for (uint8_t i = 0; i < len; i++) {
      packet[p++] = data[i];
      sum = (uint8_t)(sum + data[i]);
    }
    packet[p++] = (uint8_t)(~sum + 1);
    packet[p++] = 0x00;
#if PN532_I2C_V3
    esp_err_t err =
        i2c_master_transmit((i2c_master_dev_handle_t)dev_, packet, p, XFER_MS);
#else
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if (!cmd) return false;
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (uint8_t)((addr_ << 1) | I2C_MASTER_WRITE), true);
    i2c_master_write(cmd, packet, (size_t)p, true);
    i2c_master_stop(cmd);
    esp_err_t err = i2c_master_cmd_begin(I2C_NUM_0, cmd, pdMS_TO_TICKS(XFER_MS));
    i2c_cmd_link_delete(cmd);
#endif
    if (err != ESP_OK) {
      Serial.printf("yaz cmd=%02X %s\n", data[0], esp_err_to_name(err));
      hexYaz("yaz paket", packet, p);
      if (err == ESP_ERR_TIMEOUT || err == ESP_ERR_INVALID_STATE) bozuk_ = true;
      return false;
    }
    return true;
  }

  bool okuBayt(uint8_t *buf, int n, int timeoutMs) {
    if (!dev_ || n <= 0) return false;
#if PN532_I2C_V3
    esp_err_t err = i2c_master_receive((i2c_master_dev_handle_t)dev_, buf, (size_t)n,
                                       timeoutMs);
#else
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if (!cmd) return false;
    i2c_master_start(cmd);
    i2c_master_write_byte(cmd, (uint8_t)((addr_ << 1) | I2C_MASTER_READ), true);
    i2c_master_read(cmd, buf, (size_t)n, I2C_MASTER_LAST_NACK);
    i2c_master_stop(cmd);
    esp_err_t err = i2c_master_cmd_begin(I2C_NUM_0, cmd, pdMS_TO_TICKS(timeoutMs));
    i2c_cmd_link_delete(cmd);
#endif
    if (err != ESP_OK) {
      Serial.printf("oku %d bayt %s\n", n, esp_err_to_name(err));
      if (err == ESP_ERR_TIMEOUT || err == ESP_ERR_INVALID_STATE) bozuk_ = true;
      return false;
    }
    return true;
  }

  bool hazirBekle(uint16_t timeoutMs) {
    uint32_t start = millis();
    while ((uint32_t)(millis() - start) <= timeoutMs) {
      uint8_t st = 0;
      if (!okuBayt(&st, 1, 40)) return false;
      if (st == 0x01) return true;
      delay(4);
      yield();
    }
    Serial.println("hazir degil (durum 0x01 gelmedi)");
    return false;
  }

  bool ackOku() {
    uint8_t b[7];
    if (!okuBayt(b, 7, XFER_MS)) return false;
    static const uint8_t ack[6] = {0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00};
    bool oldu = b[0] == 0x01 && memcmp(b + 1, ack, 6) == 0;
    if (oldu) hexYaz("ACK", b, 7);
    else hexZorla("ACK", b, 7);
    if (oldu) return true;
    Serial.println("ACK cercevesi degil");
    return false;
  }

  bool cevapOku(uint8_t *pd, uint8_t *pdLen) {
    uint8_t raw[64];
    if (!okuBayt(raw, (int)sizeof raw, 300)) return false;
    auto bozukCerceve = [&](const char *neden) {
      hexZorla("cevap", raw, (int)sizeof raw);
      Serial.println(neden);
      return false;
    };
    if (raw[0] != 0x01 || raw[1] != 0x00 || raw[2] != 0x00 || raw[3] != 0xFF) {
      return bozukCerceve("baslik 01 00 00 FF degil");
    }
    uint8_t L = raw[4];
    if ((uint8_t)(L + raw[5]) != 0 || L < 2 || L > 40 || raw[6] != 0xD5) {
      Serial.printf("LEN=%u TFI=%02X\n", L, raw[6]);
      return bozukCerceve("LEN veya TFI gecersiz");
    }
    int need = 8 + (int)L;
    if (need > (int)sizeof raw) return bozukCerceve("cerceve bu okumaya sigmaz");
    uint8_t sum = 0;
    for (uint8_t i = 0; i < L; i++) sum = (uint8_t)(sum + raw[6 + i]);
    if ((uint8_t)(sum + raw[6 + L]) != 0 || raw[7 + L] != 0x00) {
      return bozukCerceve("checksum veya son bayt hatali");
    }
    hexYaz("cevap", raw, need);
    *pdLen = (uint8_t)(L - 1);
    memcpy(pd, raw + 7, L - 1);
    return true;
  }

  int sda_;
  int scl_;
  uint8_t addr_;
  uint32_t hz_;
  void *bus_;
  void *dev_;
  bool bozuk_;
};

static Pn532 okuyucu(I2C_SDA, I2C_SCL, PN532_ADRES, PN532_I2C_HZ);
static bool hazir = false;

static bool kur() {
  if (!okuyucu.acik() && !okuyucu.begin()) return false;
  if (!okuyucu.uyandir()) {
    if (okuyucu.bozuk()) okuyucu.kurtar();
    if (!okuyucu.uyandir()) return false;
  }
  bool fw = false;
  for (int i = 0; i < 3 && !fw; i++) {
    if (i && okuyucu.bozuk()) okuyucu.kurtar();
    fw = okuyucu.firmware(400);
  }
  if (!fw) return false;
  if (!okuyucu.samAyar(400)) return false;
  if (!okuyucu.pasifDeneme(2, 400)) return false;
  return true;
}

bool pn532Hazir() { return hazir && okuyucu.acik() && !okuyucu.bozuk(); }

void pn532Birak() { hazir = false; }

bool pn532Baslat() {
  if (pn532Hazir()) return true;
  if (okuyucu.bozuk()) okuyucu.kurtar();
  hazir = kur();
  return hazir;
}

PnDurum pn532KartOku(char *uidHex, size_t n) {
  if (!pn532Hazir() || !uidHex || n < 9) return PnDurum::Hata;
  uidHex[0] = 0;
  PnDurum s = okuyucu.oku(uidHex, n, 100);
  if (s == PnDurum::Hata || okuyucu.bozuk()) {
    if (okuyucu.bozuk()) {
      okuyucu.kurtar();
      hazir = kur();
    }
    return PnDurum::Hata;
  }
  return s;
}
