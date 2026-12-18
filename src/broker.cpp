#include "broker.hpp"

#include <cerrno>
#include <cstring>
#include <exception>
#include <iostream>
#include <string_view>
#include <utility>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "routing.hpp"

namespace {

// Son sistem çağrısının hatasını "what: açıklama" biçiminde raporlar.
// errno, strerror çağrısından önce okunur (cerr yazarken değişebilir).
void log_errno(const char* what)
{
    int err = errno;
    std::cerr << what << ": " << std::strerror(err) << '\n';
}

// Socket dosyasını siler. Dosya zaten yoksa (ENOENT) sorun değildir.
void remove_socket_file(const std::string& path)
{
    if (::unlink(path.c_str()) == -1 && errno != ENOENT) {
        log_errno("unlink");
    }
}

/*
 * fd'yi non-blocking moda alır.
 * fcntl(F_GETFL) mevcut bayrakları okur, F_SETFL ile O_NONBLOCK eklenir.
 * Böylece accept/read/write veri yoksa beklemek yerine hemen EAGAIN döner;
 * tek thread'li poll() döngüsünün hiçbir istemcide takılmaması için şart.
 */
bool set_nonblocking(int fd)
{
    int flags = ::fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        log_errno("fcntl(F_GETFL)");
        return false;
    }
    if (::fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        log_errno("fcntl(F_SETFL)");
        return false;
    }
    return true;
}

/*
 * POSIX soket fonksiyonları genel "struct sockaddr*" bekler; somut adres
 * tipi (sockaddr_un) bu genel tipe dönüştürülerek verilir. C'deki cast'in
 * C++ karşılığı reinterpret_cast; POSIX bu kullanımı garanti eder.
 */
const sockaddr* as_sockaddr(const sockaddr_un& addr)
{
    return reinterpret_cast<const sockaddr*>(&addr);
}

/*
 * Önceki çalıştırmadan kalmış socket dosyasını güvenli şekilde temizler.
 * Dönüş: true = bind için yol hazır, false = devam edilemez.
 *
 * Mantık:
 *  - Dosya yoksa: yapılacak bir şey yok.
 *  - Dosya socket değilse: yanlışlıkla başka bir dosyayı silmemek için dur.
 *  - Socket ise connect() dene: biri cevap veriyorsa başka bir broker
 *    çalışıyordur, dur. ECONNREFUSED ise dosya "ölü"dür, unlink et.
 */
bool clear_stale_socket(const sockaddr_un& addr)
{
    struct stat st {};

    if (::lstat(addr.sun_path, &st) == -1) {
        if (errno == ENOENT) {
            return true;
        }
        log_errno("lstat");
        return false;
    }

    if (!S_ISSOCK(st.st_mode)) {
        std::cerr << "broker: " << addr.sun_path
                  << " var ama socket dosyası değil, silinmedi\n";
        return false;
    }

    UniqueFd probe(::socket(AF_UNIX, SOCK_STREAM, 0));
    if (!probe) {
        log_errno("socket (probe)");
        return false;
    }

    int rc = ::connect(probe.get(), as_sockaddr(addr), sizeof addr);
    int saved_errno = errno;
    probe.reset();  // deneme bağlantısını hemen kapat

    if (rc == 0) {
        std::cerr << "broker: " << addr.sun_path
                  << " üzerinde zaten çalışan bir broker var\n";
        return false;
    }
    if (saved_errno != ECONNREFUSED) {
        errno = saved_errno;
        log_errno("connect (probe)");
        return false;
    }

    // Kimse dinlemiyor: önceki çökmeden kalan dosya, güvenle silinebilir.
    if (::unlink(addr.sun_path) == -1) {
        log_errno("unlink (stale socket)");
        return false;
    }
    return true;
}

} // namespace

Broker::Broker(std::string socket_path) : socket_path_(std::move(socket_path)) {}

/*
 * Temizlik sırası önemli:
 *  1) İstemciler: önce routing modülü aboneliklerini temizler, sonra fd kapanır.
 *  2) Dinleyen socket kapanır.
 *  3) Socket dosyası silinir — yalnızca biz bind ettiysek. Böylece başka bir
 *     broker zaten çalıştığı için başlayamadığımızda onun dosyasını silmeyiz.
 *  4) routing modülü kapatılır.
 */
Broker::~Broker()
{
    for (int id = 0; id < MAX_CLIENTS; ++id) {
        if (clients_[id].in_use()) {
            close_client(id);
        }
    }
    listen_fd_.reset();
    if (owns_socket_file_) {
        remove_socket_file(socket_path_);
    }
    if (routing_ready_) {
        routing::shutdown();
    }
}

bool Broker::run(const volatile std::sig_atomic_t& stop_flag)
{
    // Exception döngüden dışarı sızmaz: burada yakalanır, false döner ve
    // nesne yok olunca yıkıcı tüm kaynakları temizler.
    try {
        if (!routing::init()) {
            std::cerr << "broker: routing::init başarısız\n";
            return false;
        }
        routing_ready_ = true;

        if (!open_listen_socket()) {
            return false;
        }

        std::cout << "broker: " << socket_path_ << " dinleniyor" << std::endl;

        // Döngü SIGINT/SIGTERM ile (true) ya da poll() hatasıyla (false) biter.
        // Her iki durumda da asıl temizliği yıkıcı yapar.
        bool ok = event_loop(stop_flag);
        if (ok) {
            std::cout << "broker: kapanış sinyali alındı, kapatılıyor" << std::endl;
        }
        return ok;
    } catch (const std::exception& e) {
        std::cerr << "broker: beklenmeyen hata: " << e.what() << '\n';
    } catch (...) {
        std::cerr << "broker: bilinmeyen hata\n";
    }
    return false;
}

/*
 * Dinleyen UNIX domain socket'i oluşturur ve listen_fd_'ye yerleştirir.
 * Hata durumunda yerel UniqueFd kapsamdan çıkarken fd'yi kendisi kapatır;
 * bind sonrası oluşan socket dosyasını ise yıkıcı siler (owns_socket_file_).
 */
bool Broker::open_listen_socket()
{
    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;

    // sun_path sabit boyutlu bir dizi (Linux'ta 108 byte); sonundaki '\0'
    // için de yer kalmalı. Sığmayan yolu sessizce kesmek yerine reddediyoruz.
    if (socket_path_.size() >= sizeof addr.sun_path) {
        std::cerr << "broker: socket yolu çok uzun (en fazla "
                  << sizeof addr.sun_path - 1 << " karakter)\n";
        return false;
    }
    std::memcpy(addr.sun_path, socket_path_.c_str(), socket_path_.size() + 1);

    if (!clear_stale_socket(addr)) {
        return false;
    }

    // AF_UNIX: aynı makinedeki süreçler arası iletişim, adres bir dosya yolu.
    // SOCK_STREAM: bağlantılı, sıralı bir byte akışı (TCP benzeri).
    UniqueFd fd(::socket(AF_UNIX, SOCK_STREAM, 0));
    if (!fd) {
        log_errno("socket");
        return false;
    }

    // bind: socket'i dosya yoluna bağlar; socket dosyası bu anda oluşur.
    if (::bind(fd.get(), as_sockaddr(addr), sizeof addr) == -1) {
        log_errno("bind");
        return false;
    }
    owns_socket_file_ = true;

    // listen: socket'i pasif (dinleyen) yapar. SOMAXCONN, henüz accept
    // edilmemiş bağlantılar için çekirdeğin tutacağı en büyük kuyruk.
    if (::listen(fd.get(), SOMAXCONN) == -1) {
        log_errno("listen");
        return false;
    }

    if (!set_nonblocking(fd.get())) {
        return false;
    }

    listen_fd_ = std::move(fd);  // sahiplik Broker nesnesine geçer
    return true;
}

int Broker::find_free_slot() const
{
    for (int id = 0; id < MAX_CLIENTS; ++id) {
        if (!clients_[id].in_use()) {
            return id;
        }
    }
    return -1;
}

/*
 * İstemciyi kapatır: önce Üye 2'nin modülüne aboneliklerini ve kuyruğunu
 * temizlettir, sonra fd'yi kapat (slot bununla birlikte boşalır).
 */
void Broker::close_client(int id)
{
    routing::client_remove(id);
    clients_[id].reset();               // fd kapanır, giriş tamponu temizlenir
    std::cout << "broker: istemci " << id << " ayrıldı" << std::endl;
}

/*
 * Bekleyen tüm bağlantıları kabul eder.
 * Dinleyen socket non-blocking olduğu için accept() kuyruk boşalınca
 * EAGAIN döner; böylece tek bir POLLIN olayında gelen birden fazla
 * bağlantıyı döngüde alabiliriz.
 */
void Broker::accept_clients()
{
    for (;;) {
        // accept: dinleyen socket'in kuyruğundan bir bağlantı alır ve o
        // istemciyle konuşmak için YENİ bir fd döndürür. Adres bilgisine
        // ihtiyacımız olmadığı için son iki argüman nullptr.
        // Dönen fd hemen UniqueFd'ye konur: aşağıdaki herhangi bir
        // "continue" dalında kapsamdan çıkınca otomatik kapanır.
        UniqueFd fd(::accept(listen_fd_.get(), nullptr, nullptr));
        if (!fd) {
            if (errno == EINTR || errno == ECONNABORTED) {
                continue;               // sinyal / istemci vazgeçti: tekrar dene
            }
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                log_errno("accept");    // ör. EMFILE: fd sınırı doldu
            }
            return;                     // EAGAIN: bekleyen bağlantı kalmadı
        }

        int id = find_free_slot();
        if (id == -1) {
            std::cerr << "broker: istemci sınırı (" << MAX_CLIENTS
                      << ") dolu, bağlantı reddedildi\n";
            continue;                   // fd burada otomatik kapanır
        }

        // accept'in döndürdüğü fd, dinleyen socket'in O_NONBLOCK bayrağını
        // (Linux'ta) miras almaz; ayrıca ayarlamamız gerekir.
        if (!set_nonblocking(fd.get())) {
            continue;
        }
        if (!routing::client_add(id)) {
            std::cerr << "broker: routing::client_add(" << id << ") başarısız\n";
            continue;
        }

        int raw = fd.get();
        clients_[id].fd = std::move(fd);  // sahiplik istemci tablosuna geçer
        std::cout << "broker: istemci " << id << " bağlandı (fd=" << raw << ")"
                  << std::endl;
    }
}

/*
 * İstemciden gelen veriyi okur ve satır tamponuna verir.
 *
 * POLLIN başına YALNIZCA BİR read() yapılır. poll() level-triggered'dır:
 * okunmamış veri kalırsa bir sonraki turda yine POLLIN döner. Böylece çok
 * veri gönderen bir istemci döngüyü tekeline alamaz, diğer istemciler de
 * her turda sıra alır (adillik).
 *
 * read() == 0: karşı taraf bağlantıyı kapattı (EOF).
 */
void Broker::handle_readable(int id)
{
    std::array<char, 4096> buf;
    ssize_t n;

    do {
        n = ::read(clients_[id].fd.get(), buf.data(), buf.size());
    } while (n == -1 && errno == EINTR);

    if (n > 0) {
        clients_[id].process_input(
            id, std::string_view(buf.data(), static_cast<std::size_t>(n)));
        return;
    }
    if (n == 0) {
        close_client(id);               // karşı taraf bağlantıyı kapattı
        return;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        return;                         // şimdilik okunacak veri yok
    }
    log_errno("read");                  // ör. ECONNRESET
    close_client(id);
}

/*
 * İstemcinin çıkış kuyruğundaki veriyi socket'e yazar.
 *
 * write(): veriyi çekirdeğin bu socket için tuttuğu gönderme tamponuna
 * kopyalar ve kaç byte aldığını döndürür. Non-blocking socket'te tampon
 * kısmen doluysa istenenden AZ byte yazabilir (kısmi yazma); tamamen
 * doluysa beklemek yerine -1/EAGAIN döner.
 *
 * Kısmi yazmada konum: yazılan n byte routing::consume() ile kuyruktan
 * düşülür; kuyruk her zaman gönderilmemiş ilk byte'tan başlar. Broker'ın
 * ayrı bir ofset tutmasına gerek kalmaz.
 *
 * send(..., MSG_NOSIGNAL) yerine write(): SIGPIPE zaten yok sayılıyor
 * (main.cpp), kopmuş istemciye yazma -1/EPIPE döner. MSG_NOSIGNAL macOS'ta
 * yok; write() ile kod her iki sistemde de derlenir.
 */
void Broker::handle_writable(int id)
{
    for (;;) {
        std::string_view data = routing::pending(id);
        if (data.empty()) {
            return;                     // kuyruk boşaldı: sonraki turda POLLOUT izlenmez
        }

        ssize_t n = ::write(clients_[id].fd.get(), data.data(), data.size());
        if (n > 0) {
            routing::consume(id, static_cast<std::size_t>(n));
            continue;                   // kalan varsa yazmayı sürdür
        }
        if (n == -1 && errno == EINTR) {
            continue;                   // sinyal kesti: tekrar dene
        }
        if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return;                     // gönderme tamponu dolu: diğer istemcilere geç,
                                        // POLLOUT gelince kaldığımız yerden devam
        }
        // EPIPE/ECONNRESET: istemci gitmiş. (n == 0 boş olmayan veri için
        // beklenmez; olursa da ilerleme olmadığından bağlantıyı kapatırız.)
        if (n == -1) {
            log_errno("write");
        }
        close_client(id);
        return;
    }
}

/*
 * Çıkış kuyruğu MAX_OUT_QUEUE'yu aşan (veriyi okuyamayacak kadar yavaş)
 * istemcileri kapatır. Kapatmak, tek bir yavaş istemci yüzünden broker'ın
 * belleğinin sınırsız büyümesini engeller; diğer istemciler etkilenmez.
 */
void Broker::close_overflowed_clients()
{
    for (int id = 0; id < MAX_CLIENTS; ++id) {
        if (clients_[id].in_use() && routing::overflowed(id)) {
            std::cerr << "broker: istemci " << id
                      << " yavaş istemci (çıkış kuyruğu taşmış), kapatılıyor\n";
            close_client(id);
        }
    }
}

/*
 * Ana olay döngüsü (tek thread).
 * Her turda izlenecek fd'lerin listesi baştan kurulur: [0] dinleyen socket,
 * sonrakiler bağlı istemciler. poll() bunlardan en az biri hazır olana kadar
 * bekler; böylece boşta CPU harcamadan hiçbir istemcide takılmadan çalışırız.
 *
 * Diziler sabit boyutlu std::array: döngü içinde bellek ayırma yok, dolayısıyla
 * bad_alloc da yok.
 *
 * Kapanış: stop_flag her turun başında kontrol edilir. Sinyal poll()
 * beklerken gelirse poll() -1/EINTR döner (SA_RESTART yok), döngü başa
 * döner ve bayrağı görür.
 *
 * Dönüş: true = sinyalle temiz çıkış, false = poll() hatası.
 */
bool Broker::event_loop(const volatile std::sig_atomic_t& stop_flag)
{
    std::array<pollfd, MAX_CLIENTS + 1> pfds{};
    std::array<int, MAX_CLIENTS + 1> slot_of{};  // pfds indeksi -> client_id

    while (!stop_flag) {
        int nfds = 0;

        pfds[nfds] = pollfd{listen_fd_.get(), POLLIN, 0};
        slot_of[nfds] = -1;
        ++nfds;

        // Yavaş istemciler: bir istemcinin PUB'u BAŞKA bir istemcinin
        // kuyruğunu taşırabilir. Bu yüzden taşma, o anda işlenen istemciye
        // bağlı değil; her turun başında tüm istemciler için kontrol edilir.
        close_overflowed_clients();

        for (int id = 0; id < MAX_CLIENTS; ++id) {
            if (!clients_[id].in_use()) {
                continue;
            }
            // POLLOUT yalnızca gönderilecek veri varsa izlenir. Boşta bir
            // socket neredeyse her zaman yazılabilir olduğundan, sürekli
            // izlersek poll() hemen döner ve döngü CPU'yu %100 yakar.
            short events = POLLIN;
            if (!routing::pending(id).empty()) {
                events |= POLLOUT;
            }
            pfds[nfds] = pollfd{clients_[id].fd.get(), events, 0};
            slot_of[nfds] = id;
            ++nfds;
        }

        // Zaman aşımı -1: bir olay gelene kadar süresiz bekle.
        int ready = ::poll(pfds.data(), static_cast<nfds_t>(nfds), -1);
        if (ready == -1) {
            if (errno == EINTR) {
                continue;               // sinyal geldi: başa dön, bayrağı kontrol et
            }
            log_errno("poll");
            return false;
        }

        // Önce mevcut istemciler (yeni kabul edilenler bu turun listesinde yok).
        for (int k = 1; k < nfds; ++k) {
            int   id = slot_of[k];
            short re = pfds[k].revents;

            if (re == 0) {
                continue;
            }
            if (re & (POLLIN | POLLHUP)) {
                // POLLHUP'ta da read() yapıyoruz: kapanmadan önce gönderilmiş
                // son veri olabilir; read() == 0 kapanışı kesinleştirir.
                handle_readable(id);
            } else if (re & (POLLERR | POLLNVAL)) {
                close_client(id);
                continue;
            }
            // Okuma sırasında istemci kapanmış olabilir: önce kontrol et.
            if ((re & POLLOUT) && clients_[id].in_use()) {
                handle_writable(id);
            }
        }

        if (pfds[0].revents & POLLIN) {
            accept_clients();
        }
    }
    return true;
}
