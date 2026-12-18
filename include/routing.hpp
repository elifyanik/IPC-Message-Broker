#ifndef ROUTING_HPP
#define ROUTING_HPP

/*
 * ============================================================
 *  ORTAK ARAYÜZ — Broker Core (Üye 1) <-> Routing Engine (Üye 2)
 *  C++ sürümü (seçenek B). Üye 2 tarafından onaylandı.
 *  Değişiklik gerekirse ekipçe kararlaştırılır.
 * ============================================================
 *
 * client_id: broker'ın istemciye verdiği slot numarası, 0..MAX_CLIENTS-1.
 * Bir slot, bağlantı kapanıp routing::client_remove() çağrılana kadar
 * aynı istemciye aittir; sonra yeni bir istemciye verilebilir.
 *
 * Exception: bu fonksiyonların exception atmaması beklenir. Atarsa broker
 * yakalar ve temiz kapanış yapar (exception döngüden dışarı sızmaz).
 */

#include <cstddef>
#include <string_view>

namespace routing {

// Program başında / sonunda bir kez çağrılır. true = başarı.
bool init();
void shutdown();

// Yeni bağlantı kabul edildiğinde çağrılır. true = başarı.
bool client_add(int client_id);

// Bağlantı kapanınca çağrılır: abonelikleri ve çıkış kuyruğunu temizler.
void client_remove(int client_id);

/*
 * Tam bir komut satırını işler. line: '\n' içermez, uzunluğu en fazla
 * MAX_LINE_LEN. line yalnızca çağrı süresince geçerlidir; saklanacaksa
 * kopyalanmalıdır. Yanıtlar (OK/ERR) ve MSG'ler ilgili istemcilerin çıkış
 * kuyruklarına eklenir; broker bunları sonra yazar.
 */
void handle_line(int client_id, std::string_view line);

// Broker MAX_LINE_LEN'den uzun bir satır gördüğünde çağırır
// (istemciye ERR MESSAGE_TOO_LONG kuyruklanır).
void line_too_long(int client_id);

/*
 * Çıkış kuyruğu erişimi:
 *  - pending: yazılmayı bekleyen ardışık veriyi döndürür (boş = kuyruk boş).
 *    Dönen görünüm, o istemci için bir sonraki routing çağrısına kadar geçerlidir.
 *  - consume: write() ile gönderilen n byte'ı kuyruktan düşer.
 *  - overflowed: kuyruk MAX_OUT_QUEUE'yu aştıysa true;
 *    broker bu istemciyi yavaş istemci olarak kapatır.
 */
std::string_view pending(int client_id);
void             consume(int client_id, std::size_t n);
bool             overflowed(int client_id);

} // namespace routing

#endif // ROUTING_HPP
