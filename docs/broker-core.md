# Broker Core — Kod Rehberi (Üye 1)

Bu belge broker'ın bağlantı tarafını (Broker Core) kısaca anlatır: hangi dosya ne yapar,
bir mesaj broker içinde nasıl ilerler ve hangi sistem çağrısı neden kullanılır.
Mesaj yönlendirme (SUB/UNSUB/PUB mantığı, abonelikler, çıkış kuyrukları) Üye 2'nin
`src/routing.cpp` modülündedir; Broker Core onunla yalnızca `include/routing.hpp` üzerinden konuşur.

## Derleme ve çalıştırma

```sh
make                                    # gerçek routing modülüyle derler
./broker --socket /tmp/pubsub.sock
nc -U /tmp/pubsub.sock                  # başka bir terminalde: SUB sensor / PUB sensor temp=24
python3 tests/core_tests.py             # bağlantı ve kaynak testleri
```

Routing olmadan yalnızca Broker Core'u denemek için stub:
`make clean && make ROUTING_SRC=tests/stubs/routing_stub.cpp`

## Dosyalar

| Dosya | Görevi |
|---|---|
| `src/main.cpp` | Argüman (`--socket <yol>`), sinyal işleyicileri (`sigaction`), `Broker` nesnesini oluşturup çalıştırma |
| `include/broker.hpp`, `src/broker.cpp` | Dinleyen socket, istemci tablosu, `poll()` olay döngüsü, okuma/yazma, kapanış |
| `include/connection.hpp`, `src/connection.cpp` | Bağlantı başına giriş tamponu: gelen byte'ları satırlara böler |
| `include/unique_fd.hpp` | `UniqueFd`: fd'yi otomatik kapatan RAII sınıfı |
| `include/config.hpp` | Ortak sınırlar (64 istemci, 1024 byte mesaj, 64 KB çıkış kuyruğu...) |
| `include/routing.hpp` | Broker Core ↔ Routing ortak arayüzü |
| `tests/core_tests.py` | Bağlantı/kaynak testleri (22 kontrol) |

## Genel akış

```
main()
 ├─ sinyalleri kur (SIGINT/SIGTERM → bayrak, SIGPIPE → yok say)
 └─ Broker::run()
     ├─ routing::init()
     ├─ open_listen_socket(): bayat socket temizliği → socket → bind → listen → O_NONBLOCK
     └─ event_loop()   ← bayrak 1 olana kadar döner
          her tur:
           1. taşmış (yavaş) istemcileri kapat
           2. pollfd listesini kur: [dinleyen socket] + [her istemci: POLLIN, bekleyen veri varsa POLLOUT]
           3. poll(..., -1)  — bir olay olana kadar uyu
           4. her hazır istemci: POLLIN → read() → satırlara böl → routing::handle_line()
                                 POLLOUT → routing::pending() → write() → routing::consume()
           5. dinleyen socket hazırsa: accept() ile yeni istemcileri al
 Broker yıkıcısı: tüm istemcileri kapat → dinleyen socket'i kapat → unlink(socket) → routing::shutdown()
```

Bir mesajın yolu (`PUB sensor temp=24`):
1. Yayıncının fd'si `POLLIN` verir, `handle_readable` tek bir `read()` yapar.
2. `Connection::process_input` byte'ları `\n`'e göre böler, tam satırı `routing::handle_line`'a verir.
3. Routing, `MSG sensor temp=24\n`'i her abonenin kuyruğuna, `OK PUB sensor\n`'i yayıncınınkine ekler.
4. Sonraki turda bu istemcilerin kuyruğu dolu olduğu için `POLLOUT` izlenir; `handle_writable` yazar.

## Sistem çağrıları — neden ve nasıl

- **`socket(AF_UNIX, SOCK_STREAM, 0)`** — aynı makinedeki süreçler için, adresi bir dosya yolu olan,
  bağlantılı ve sıralı byte akışı açar.
- **`bind`** — socket'i `--socket` yoluna bağlar; socket dosyası bu anda oluşur.
  Yol `sun_path`'e sığmazsa kesmek yerine reddedilir.
- **`listen(fd, SOMAXCONN)`** — socket'i dinleyen moda alır; henüz kabul edilmemiş bağlantılar çekirdekte bekler.
- **`accept`** — bekleyen bağlantı için yeni bir fd döndürür. Dinleyen socket non-blocking olduğundan
  bir döngüde `EAGAIN` gelene kadar tüm bekleyenler alınır. 64 istemci doluysa yeni bağlantı kapatılır.
- **`fcntl(F_GETFL / F_SETFL, O_NONBLOCK)`** — fd'yi non-blocking yapar: veri yoksa `read`/`write`/`accept`
  beklemek yerine hemen `EAGAIN` döner. Tek thread'in hiçbir istemcide takılmaması bunun sayesinde.
  Linux'ta `accept`'in döndürdüğü fd bu bayrağı miras almaz, ayrıca ayarlanır.
- **`poll`** — izlenen fd'lerden biri hazır olana kadar bekler (boşta CPU harcamaz).
  `POLLOUT` yalnızca gönderilecek veri varsa istenir; aksi hâlde boş socket hep yazılabilir olduğu için
  `poll` hemen döner ve döngü CPU'yu %100 kullanır.
- **`read`** — `POLLIN` başına **bir** `read()` (4096 byte). `poll` level-triggered olduğundan kalan veri
  sonraki turda tekrar `POLLIN` verir; böylece çok veri gönderen bir istemci diğerlerini aç bırakmaz (adillik).
  `read() == 0` karşı tarafın kapattığı anlamına gelir.
- **`write`** — non-blocking socket'te istenenden az byte yazabilir (kısmi yazma). Yazılan kadarı
  `routing::consume()` ile kuyruktan düşülür, kuyruk hep gönderilmemiş ilk byte'tan başlar; ayrı ofset gerekmez.
  `EAGAIN` gelince o istemci bırakılır, diğerlerine geçilir.
- **`close`** — `UniqueFd` yıkıcısında; fd hiçbir hata yolunda sızmaz.
- **`unlink`** — kapanışta socket dosyasını siler (yalnızca biz oluşturduysak). Açılışta önceki çökmeden
  kalan "bayat" dosya da silinir: dosya socket mi (`lstat`), dinleyen biri var mı (`connect` denemesi)
  kontrol edilir; çalışan bir broker'ın dosyası silinmez.
- **`sigaction`** — SIGINT/SIGTERM işleyicisi yalnızca `volatile sig_atomic_t` bayrağı set eder
  (işleyicide C++ nesnesi, `cout`, bellek ayırma yok). `SA_RESTART` kullanılmaz: sinyal gelince `poll`
  `-1/EINTR` döner, döngü bayrağı görür ve temiz kapanır. **SIGPIPE** yok sayılır: kopmuş istemciye
  `write` süreci öldürmek yerine `EPIPE` döner ve yalnızca o istemci kapatılır.
- **`EINTR`** — `read`, `write`, `accept`, `poll` sinyalle kesilirse tekrar denenir (poll'da önce bayrağa bakılır).

## Önemli tasarım kararları

**Giriş tamponu (`Connection::process_input`).** Stream socket'te mesaj sınırı yoktur: bir `read()`
yarım komut, birden fazla komut ya da birinin sonu ile diğerinin başını getirebilir. Üç durum var:
- `\n` var → tampon + parça = tam satır, routing'e verilir. Tampon boşsa satır kopyalanmadan verilir.
- `\n` yok → parça tampona eklenir.
- Satır `MAX_LINE_LEN`'i (4 + 64 + 1 + 1024 byte) aşarsa → bir kez `ERR MESSAGE_TOO_LONG`, tampon boşaltılır,
  satırın kalanı bir sonraki `\n`'e kadar atılır. Bağlantı açık kalır. Tampon bu sınırı hiç geçmez,
  yani bir istemci broker belleğini şişiremez. Satır sonundaki `\r` (CRLF) atılır.

**Yavaş istemci (kabul testi 4).** Okumayan bir abonenin kuyruğu routing'de birikir; 64 KB'ı aşınca
routing `overflowed()` ile bildirir, broker her turun başında bu istemcileri kapatır. Diğer istemcilere
yazma hiç beklemez, çünkü tüm socket'ler non-blocking ve `EAGAIN` gelen istemci atlanır. Taşma, o anda
işlenen istemciye değil başka birinin `PUB`'una bağlı olabildiği için kontrol her turda tüm istemcilere yapılır.

**İstemci tablosu.** Sabit boyutlu `std::array<Connection, 64>`; dizi indeksi routing'deki `client_id`'dir.
Slot doluluğu fd'nin geçerliliğinden anlaşılır. Kapanışta önce `routing::client_remove(id)` (abonelikler ve
kuyruk temizlenir), sonra fd kapanır; slot yeni istemciye hazırdır.

**RAII ve hata yönetimi.** `UniqueFd` kopyalanamaz, taşınabilir; fd sahipliği `std::move` ile devredilir.
`Broker` yıkıcısı hangi aşamada hata olursa olsun tüm kaynakları temizler. Her sistem çağrısının dönüş
değeri kontrol edilir, hata `strerror(errno)` ile raporlanır. Exception döngüden dışarı sızmaz:
`run()` yakalar, yıkıcı temizler. Olay döngüsünde bellek ayırma yoktur (`pollfd` dizisi sabit boyutlu).

## Testler

`python3 tests/core_tests.py` her test için kendi broker'ını başlatır ve sonunda kapatır:

- 64 istemci aynı anda bağlı, 65. istemci reddediliyor
- byte byte gelen komut
- tek okumada birden fazla komut ve yarım komut
- CRLF
- 1024/1025 byte sınırı
- birden fazla `read()`'e yayılan 10 KB satır
- yavaş abone kapatılırken yayıncı ve hızlı abone etkilenmiyor
- ani kopma (RST)
- kopan istemcinin aboneliğinin temizlenmesi
- 300 bağlan-kop döngüsü ve fd sayımı
- istemciler bağlıyken SIGTERM/SIGINT
- SIGKILL sonrası kalan bayat socket

Bellek ve fd sızıntısı kontrolü (Linux):

```sh
make clean && make
python3 tests/core_tests.py
valgrind --leak-check=full --track-fds=yes ./broker --socket /tmp/pubsub.sock
# başka terminalde birkaç nc -U istemcisiyle SUB/PUB yap, sonra broker'a Ctrl+C
# beklenen: "All heap blocks were freed", açık fd yalnızca 0/1/2
```
