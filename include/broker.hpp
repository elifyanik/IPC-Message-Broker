#ifndef BROKER_HPP
#define BROKER_HPP

#include <array>
#include <csignal>
#include <string>

#include "config.hpp"
#include "connection.hpp"
#include "unique_fd.hpp"

/*
 * Broker — dinleyen socket, istemci tablosu ve poll() olay döngüsü.
 *
 * Kaynak yönetimi RAII ile: yıkıcı tüm istemcileri kapatır, dinleyen
 * socket'i kapatır, socket dosyasını (yalnızca biz oluşturduysak) siler
 * ve routing modülünü kapatır. Hata hangi aşamada olursa olsun nesne
 * yok olunca temizlik yapılmış olur.
 */
class Broker {
public:
    explicit Broker(std::string socket_path);
    ~Broker();

    // Tek bir broker nesnesi kaynakların sahibidir: kopyalama/taşıma yok.
    Broker(const Broker&) = delete;
    Broker& operator=(const Broker&) = delete;

    // Broker'ı başlatır ve döngü bitene kadar çalıştırır.
    // stop_flag: sinyal işleyicinin set ettiği bayrak (main.cpp); 1 olunca
    // döngü biter ve temiz kapanış yapılır.
    // true = temiz bitiş, false = başlatma/çalışma hatası.
    bool run(const volatile std::sig_atomic_t& stop_flag);

private:
    bool open_listen_socket();
    bool event_loop(const volatile std::sig_atomic_t& stop_flag);
    void accept_clients();
    void handle_readable(int id);
    void handle_writable(int id);
    void close_overflowed_clients();
    void close_client(int id);
    int  find_free_slot() const;

    std::string socket_path_;
    UniqueFd    listen_fd_;
    std::array<Connection, MAX_CLIENTS> clients_{};  // indeks = client_id

    bool routing_ready_    = false;  // routing::init() başarılı oldu mu
    bool owns_socket_file_ = false;  // socket dosyasını biz mi oluşturduk (bind)
};

#endif // BROKER_HPP
