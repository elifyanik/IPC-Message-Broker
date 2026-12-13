#ifndef ROUTING_H
#define ROUTING_H

/*
 * ============================================================
 *  TASLAK ARAYÜZ — Broker Core (Üye 1) <-> Routing Engine (Üye 2)
 *  Ekipçe onaylanana kadar değişebilir.
 * ============================================================
 *
 * client_id: broker'ın istemciye verdiği slot numarası, 0..MAX_CLIENTS-1.
 * Bir slot, bağlantı kapanıp routing_client_remove() çağrılana kadar
 * aynı istemciye aittir; sonra yeni bir istemciye verilebilir.
 */

#include <stddef.h>

/* Program başında / sonunda bir kez çağrılır. 0 = başarı, -1 = hata. */
int  routing_init(void);
void routing_shutdown(void);

/* Yeni bağlantı kabul edildiğinde çağrılır. 0 = başarı, -1 = hata. */
int  routing_client_add(int client_id);

/* Bağlantı kapanınca çağrılır: abonelikleri ve çıkış kuyruğunu temizler. */
void routing_client_remove(int client_id);

/*
 * Tam bir komut satırını işler. line: '\n' içermez, NUL ile biter,
 * uzunluğu en fazla MAX_LINE_LEN. Yanıtlar (OK/ERR) ve MSG'ler ilgili
 * istemcilerin çıkış kuyruklarına eklenir; broker bunları sonra yazar.
 */
void routing_handle_line(int client_id, const char *line);

/* Broker MAX_LINE_LEN'den uzun bir satır gördüğünde çağırır
 * (istemciye ERR MESSAGE_TOO_LONG kuyruklanır). */
void routing_line_too_long(int client_id);

/*
 * Çıkış kuyruğu erişimi:
 *  - routing_pending: yazılmayı bekleyen ardışık veriyi döndürür
 *    (*data onu gösterir, dönüş değeri byte sayısı; 0 = boş).
 *  - routing_consume: write() ile gönderilen n byte'ı kuyruktan düşer.
 *  - routing_overflowed: kuyruk MAX_OUT_QUEUE'yu aştıysa 1 döner;
 *    broker bu istemciyi yavaş istemci olarak kapatır.
 */
size_t routing_pending(int client_id, const char **data);
void   routing_consume(int client_id, size_t n);
int    routing_overflowed(int client_id);

#endif /* ROUTING_H */
