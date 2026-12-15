#include "kart_kayit.h"

#include "api_config.h"
#include "tabby_crypto.h"
#include "tabby_net.h"

#include <Preferences.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <stdio.h>
#include <string.h>

// Bu depodaki olay govdesinde "yetkisiz erişim" icin ayri bir alan yok.
// Cevap tarafunda insan metni "mesaj" alanidir; etiket oraya konur.
// UTF-8: yetkisiz erişim (ş = U+015F).
static const char KART_MESAJ[] = "yetkisiz eri\xC5\x9Fim";
static const uint32_t KART_SIHIR = 0x314B5452u;
static const char *KART_NVS_AD = "tabby";
static const char *KART_NVS_ANAHTAR = "kartq";

struct Saklanan {
  char uid[21];
  char id[40];
  uint32_t ts;
};

struct Blob {
  uint32_t sihir;
  uint16_t bas;
  uint16_t n;
  Saklanan kayit[KART_KUYRUK_ADET];
};

struct Ram {
  Saklanan sak;
  uint8_t deneme;
  uint32_t sonMs;
};

static Ram kuyruk[KART_KUYRUK_ADET];
static uint16_t bas = 0;
static uint16_t adet = 0;
static bool nvsKirli = false;
static SemaphoreHandle_t kilit = nullptr;

static bool kilitAl() {
  if (!kilit) return false;
  return xSemaphoreTake(kilit, pdMS_TO_TICKS(500)) == pdTRUE;
}

static void kilitBirak() { xSemaphoreGive(kilit); }

static bool uidGecerli(const char *uid) {
  if (!uid) return false;
  size_t n = strlen(uid);
  if (n < 8 || n > 20 || (n & 1u)) return false;
  for (size_t i = 0; i < n; i++) {
    char c = uid[i];
    bool hex = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F');
    if (!hex) return false;
  }
  return true;
}

static bool kaydet() {
  Blob blob;
  memset(&blob, 0, sizeof blob);
  blob.sihir = KART_SIHIR;
  blob.bas = 0;
  blob.n = adet;
  for (uint16_t i = 0; i < adet; i++) {
    uint16_t ix = (uint16_t)((bas + i) % KART_KUYRUK_ADET);
    blob.kayit[i] = kuyruk[ix].sak;
  }
  Preferences p;
  if (!p.begin(KART_NVS_AD, false)) return false;
  size_t yaz = p.putBytes(KART_NVS_ANAHTAR, &blob, sizeof blob);
  p.end();
  return yaz == sizeof blob;
}

static void yukle() {
  bas = 0;
  adet = 0;
  memset(kuyruk, 0, sizeof kuyruk);
  Preferences p;
  if (!p.begin(KART_NVS_AD, true)) return;
  Blob blob;
  memset(&blob, 0, sizeof blob);
  size_t n = p.getBytes(KART_NVS_ANAHTAR, &blob, sizeof blob);
  p.end();
  if (n != sizeof blob || blob.sihir != KART_SIHIR) return;
  if (blob.n > KART_KUYRUK_ADET) return;
  adet = blob.n;
  for (uint16_t i = 0; i < adet; i++) {
    if (!uidGecerli(blob.kayit[i].uid) || !blob.kayit[i].id[0]) {
      adet = 0;
      return;
    }
    kuyruk[i].sak = blob.kayit[i];
    kuyruk[i].deneme = 0;
    kuyruk[i].sonMs = 0;
  }
  bas = 0;
}

void kartKayitBaslat() {
  if (kilit) return;
  kilit = xSemaphoreCreateMutex();
  if (!kilitAl()) return;
  yukle();
  kilitBirak();
}

bool kartKayitEkle(const char *uidHex, uint32_t ts) {
  kartKayitBaslat();
  if (!uidGecerli(uidHex) || !kilitAl()) return false;
  bool oldu = false;
  if (adet < KART_KUYRUK_ADET) {
    uint16_t ix = (uint16_t)((bas + adet) % KART_KUYRUK_ADET);
    memset(&kuyruk[ix], 0, sizeof kuyruk[ix]);
    strncpy(kuyruk[ix].sak.uid, uidHex, sizeof kuyruk[ix].sak.uid - 1);
    tabbyUuid(kuyruk[ix].sak.id, sizeof kuyruk[ix].sak.id);
    kuyruk[ix].sak.ts = ts;
    if (kuyruk[ix].sak.id[0]) {
      adet++;
      if (!kaydet()) nvsKirli = true;
      oldu = true;
    }
  }
  kilitBirak();
  return oldu;
}

bool kartKayitOnay(const char *msgId) {
  if (!msgId || !msgId[0] || !kilit) return false;
  if (!kilitAl()) return false;
  bool oldu = false;
  if (adet > 0 && strcmp(kuyruk[bas].sak.id, msgId) == 0) {
    bas = (uint16_t)((bas + 1) % KART_KUYRUK_ADET);
    adet--;
    if (!kaydet()) nvsKirli = true;
    oldu = true;
  }
  kilitBirak();
  return oldu;
}

static bool govdeYaz(const Saklanan &s, char *govde, size_t n) {
  const char *mac = tabbyMac();
  if (!mac || !mac[0]) return false;
  int yaz = snprintf(govde, n,
                     "{\"msg_id\":\"%s\",\"ts\":%u,\"tip\":\"gecis\","
                     "\"kaynak\":\"kart\",\"kart\":\"%s\",\"mesaj\":\"%s\","
                     "\"cihazId\":\"%s\",\"mac\":\"%s\"}",
                     s.id, (unsigned)s.ts, s.uid, KART_MESAJ, CIHAZ_ID, mac);
  return yaz > 0 && (size_t)yaz < n;
}

void kartKayitSurdur() {
  if (!kilitAl()) return;
  if (nvsKirli && kaydet()) nvsKirli = false;
  if (adet == 0) {
    kilitBirak();
    return;
  }
  Ram k = kuyruk[bas];
  if (k.deneme != 0) {
    uint32_t bekle = 2000u << (k.deneme > 4 ? 4 : k.deneme);
    if (bekle > 30000u) bekle = 30000u;
    if ((int32_t)(millis() - k.sonMs) < (int32_t)bekle) {
      kilitBirak();
      return;
    }
  }
  char id[40];
  strncpy(id, k.sak.id, sizeof id - 1);
  id[sizeof id - 1] = 0;
  char govde[320];
  bool govdeTamam = govdeYaz(k.sak, govde, sizeof govde);
  kilitBirak();
  if (!govdeTamam) return;
  if (!tabbyOlayYayin(govde)) return;

  if (!kilitAl()) return;
  if (adet > 0 && strcmp(kuyruk[bas].sak.id, id) == 0) {
    if (kuyruk[bas].deneme < 250) kuyruk[bas].deneme++;
    kuyruk[bas].sonMs = millis();
  }
  kilitBirak();
}
