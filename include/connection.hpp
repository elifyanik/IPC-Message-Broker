#ifndef CONNECTION_HPP
#define CONNECTION_HPP

#include <string>
#include <string_view>

#include "unique_fd.hpp"

/*
 * Bir istemci bağlantısının broker tarafındaki durumu.
 * Broker'da MAX_CLIENTS boyutunda sabit bir dizi tutulur; dizideki
 * indeks (slot numarası) routing.hpp'deki client_id olarak kullanılır.
 *
 * Slot doluluğu ayrı bir bayrakla değil, fd'nin geçerliliğiyle anlaşılır:
 * fd kapatılınca (reset) slot kendiliğinden boşalır.
 *
 * Giriş tamponu: stream socket'te "mesaj sınırı" yoktur. Bir read() yarım
 * bir komut, birden fazla komut ya da bir komutun sonu + diğerinin başını
 * getirebilir. Bu yüzden '\n' görülene kadar veriyi inbuf'ta biriktirir,
 * her tam satırı routing::handle_line()'a veririz.
 */
struct Connection {
    UniqueFd fd;

    // Henüz '\n' gelmemiş satır parçası. Boyutu hiçbir zaman
    // MAX_LINE_LEN + 1'i ('\r' payı) geçmez: istemci bellek şişiremez.
    std::string inbuf;

    // true = aşırı uzun bir satır reddedildi, satırın geri kalanı bir
    // sonraki '\n'e kadar okunup atılıyor (hata yalnızca bir kez bildirilir).
    bool discarding = false;

    bool in_use() const noexcept { return fd.valid(); }

    // read() ile gelen veriyi tampona ekler, tamamlanan satırları routing'e
    // verir. id: bu bağlantının client_id'si.
    void process_input(int id, std::string_view data);

    // Bağlantıyı kapatır ve tamponu temizler: slot yeni istemciye hazır.
    void reset() noexcept;
};

#endif // CONNECTION_HPP
