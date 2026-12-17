#ifndef CONNECTION_HPP
#define CONNECTION_HPP

#include "unique_fd.hpp"

/*
 * Bir istemci bağlantısının broker tarafındaki durumu.
 * Broker'da MAX_CLIENTS boyutunda sabit bir dizi tutulur; dizideki
 * indeks (slot numarası) routing.hpp'deki client_id olarak kullanılır.
 *
 * Slot doluluğu ayrı bir bayrakla değil, fd'nin geçerliliğiyle anlaşılır:
 * fd kapatılınca (reset) slot kendiliğinden boşalır.
 *
 * Adım 4'te buraya giriş tamponu (parçalı satırları biriktirmek için)
 * eklenecek.
 */
struct Connection {
    UniqueFd fd;

    bool in_use() const noexcept { return fd.valid(); }
};

#endif // CONNECTION_HPP
