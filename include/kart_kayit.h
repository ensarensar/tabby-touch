#pragma once

#include <stdbool.h>
#include <stdint.h>

// Cevrimdisi kart kayitlari. NVS "tabby" / "kartq".
// Sicil olay kuyrugundan ayri: o kuyruk dolunca en eskisini dusurur,
// bu kayitlar alarm sayilir ve dolu kuyrukta silinmez.
static constexpr int KART_KUYRUK_ADET = 16;

void kartKayitBaslat();

// false: UID gecersiz veya kuyruk dolu (eski kayit durur, yeni yazilmaz).
bool kartKayitEkle(const char *uidHex, uint32_t ts);

// MQTT bagliyken en eski kaydi tabby/touch/<MAC>/olay konusuna yollar.
// Onay gelmeden siradaki kayda gecmez.
void kartKayitSurdur();

// olay/cevap ayni msg_id ile gelince en bastaki kaydi siler.
// Eslesen kayit yoksa false (sicil olayi olabilir).
bool kartKayitOnay(const char *msgId);
