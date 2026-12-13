#ifndef CONNECTION_H
#define CONNECTION_H

/*
 * Bir istemci bağlantısının broker tarafındaki durumu.
 * Broker'da MAX_CLIENTS boyutunda sabit bir dizi tutulur; dizideki
 * indeks (slot numarası) routing.h'deki client_id olarak kullanılır.
 *
 * Adım 4'te buraya giriş tamponu (parçalı satırları biriktirmek için)
 * eklenecek.
 */
struct connection {
    int in_use;   /* 1: slot dolu, 0: boş */
    int fd;       /* istemcinin socket fd'si (in_use == 1 iken geçerli) */
};

#endif /* CONNECTION_H */
