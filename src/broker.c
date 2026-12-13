#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#include "broker.h"
#include "config.h"
#include "connection.h"
#include "routing.h"

/* İstemci tablosu: indeks = client_id. Statik olduğu için başta hepsi 0
 * (in_use = 0, yani boş). */
static struct connection clients[MAX_CLIENTS];

/*
 * fd'yi kapatır; close() hatasını raporlar ama programı durdurmaz.
 * (Her sistem çağrısının dönüş değeri kontrol edilir kuralı.)
 */
static void close_fd(int fd)
{
    if (close(fd) == -1) {
        perror("close");
    }
}

/* Socket dosyasını siler. Dosya zaten yoksa (ENOENT) sorun değildir. */
static void remove_socket_file(const char *path)
{
    if (unlink(path) == -1 && errno != ENOENT) {
        perror("unlink");
    }
}

/*
 * fd'yi non-blocking moda alır.
 * fcntl(F_GETFL) mevcut bayrakları okur, F_SETFL ile O_NONBLOCK eklenir.
 * Böylece accept/read/write veri yoksa beklemek yerine hemen EAGAIN döner;
 * tek thread'li poll() döngüsünün hiçbir istemcide takılmaması için şart.
 */
static int set_nonblocking(int fd)
{
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        perror("fcntl(F_GETFL)");
        return -1;
    }
    if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) == -1) {
        perror("fcntl(F_SETFL)");
        return -1;
    }
    return 0;
}

/*
 * Önceki çalıştırmadan kalmış socket dosyasını güvenli şekilde temizler.
 * Dönüş: 0 = bind için yol hazır, -1 = devam edilemez.
 *
 * Mantık:
 *  - Dosya yoksa: yapılacak bir şey yok.
 *  - Dosya socket değilse: yanlışlıkla başka bir dosyayı silmemek için dur.
 *  - Socket ise connect() dene: biri cevap veriyorsa başka bir broker
 *    çalışıyordur, dur. ECONNREFUSED ise dosya "ölü"dür, unlink et.
 */
static int clear_stale_socket(const struct sockaddr_un *addr)
{
    struct stat st;

    if (lstat(addr->sun_path, &st) == -1) {
        if (errno == ENOENT) {
            return 0;
        }
        perror("lstat");
        return -1;
    }

    if (!S_ISSOCK(st.st_mode)) {
        fprintf(stderr, "broker: %s var ama socket dosyası değil, silinmedi\n",
                addr->sun_path);
        return -1;
    }

    int probe = socket(AF_UNIX, SOCK_STREAM, 0);
    if (probe == -1) {
        perror("socket (probe)");
        return -1;
    }

    int rc = connect(probe, (const struct sockaddr *)addr, sizeof *addr);
    int saved_errno = errno;
    close_fd(probe);

    if (rc == 0) {
        fprintf(stderr, "broker: %s üzerinde zaten çalışan bir broker var\n",
                addr->sun_path);
        return -1;
    }
    if (saved_errno != ECONNREFUSED) {
        errno = saved_errno;
        perror("connect (probe)");
        return -1;
    }

    /* Kimse dinlemiyor: önceki çökmeden kalan dosya, güvenle silinebilir. */
    if (unlink(addr->sun_path) == -1) {
        perror("unlink (stale socket)");
        return -1;
    }
    return 0;
}

/*
 * Dinleyen UNIX domain socket'i oluşturur.
 * Dönüş: dinleyen fd, hata durumunda -1 (bu durumda hiçbir kaynak açık kalmaz).
 */
static int create_listen_socket(const char *path)
{
    struct sockaddr_un addr;
    memset(&addr, 0, sizeof addr);
    addr.sun_family = AF_UNIX;

    /* sun_path sabit boyutlu bir dizi (Linux'ta 108 byte); sonundaki '\0'
     * için de yer kalmalı. Sığmayan yolu sessizce kesmek yerine reddediyoruz. */
    if (strlen(path) >= sizeof addr.sun_path) {
        fprintf(stderr, "broker: socket yolu çok uzun (en fazla %zu karakter)\n",
                sizeof addr.sun_path - 1);
        return -1;
    }
    strcpy(addr.sun_path, path);

    if (clear_stale_socket(&addr) == -1) {
        return -1;
    }

    /* AF_UNIX: aynı makinedeki süreçler arası iletişim, adres bir dosya yolu.
     * SOCK_STREAM: bağlantılı, sıralı bir byte akışı (TCP benzeri). */
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (fd == -1) {
        perror("socket");
        return -1;
    }

    /* bind: socket'i dosya yoluna bağlar; socket dosyası bu anda oluşur. */
    if (bind(fd, (const struct sockaddr *)&addr, sizeof addr) == -1) {
        perror("bind");
        close_fd(fd);
        return -1;
    }

    /* listen: socket'i pasif (dinleyen) yapar. SOMAXCONN, henüz accept
     * edilmemiş bağlantılar için çekirdeğin tutacağı en büyük kuyruk. */
    if (listen(fd, SOMAXCONN) == -1) {
        perror("listen");
        close_fd(fd);
        remove_socket_file(path);
        return -1;
    }

    if (set_nonblocking(fd) == -1) {
        close_fd(fd);
        remove_socket_file(path);
        return -1;
    }

    return fd;
}

/*
 * İstemciyi kapatır: önce Üye 2'nin modülüne aboneliklerini ve kuyruğunu
 * temizlettir, sonra fd'yi kapat ve slotu boşalt.
 */
static void close_client(int id)
{
    routing_client_remove(id);
    close_fd(clients[id].fd);
    clients[id].in_use = 0;
    clients[id].fd = -1;
    printf("broker: istemci %d ayrıldı\n", id);
}

/*
 * Bekleyen tüm bağlantıları kabul eder.
 * Dinleyen socket non-blocking olduğu için accept() kuyruk boşalınca
 * EAGAIN döner; böylece tek bir POLLIN olayında gelen birden fazla
 * bağlantıyı döngüde alabiliriz.
 */
static void accept_clients(int listen_fd)
{
    for (;;) {
        /* accept: dinleyen socket'in kuyruğundan bir bağlantı alır ve o
         * istemciyle konuşmak için YENİ bir fd döndürür. Adres bilgisine
         * ihtiyacımız olmadığı için son iki argüman NULL. */
        int fd = accept(listen_fd, NULL, NULL);
        if (fd == -1) {
            if (errno == EINTR || errno == ECONNABORTED) {
                continue;               /* sinyal / istemci vazgeçti: tekrar dene */
            }
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                perror("accept");       /* ör. EMFILE: fd sınırı doldu */
            }
            return;                     /* EAGAIN: bekleyen bağlantı kalmadı */
        }

        /* Boş slot ara. */
        int id = -1;
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (!clients[i].in_use) {
                id = i;
                break;
            }
        }
        if (id == -1) {
            fprintf(stderr, "broker: istemci sınırı (%d) dolu, bağlantı reddedildi\n",
                    MAX_CLIENTS);
            close_fd(fd);
            continue;
        }

        /* accept'in döndürdüğü fd, dinleyen socket'in O_NONBLOCK bayrağını
         * (Linux'ta) miras almaz; ayrıca ayarlamamız gerekir. */
        if (set_nonblocking(fd) == -1) {
            close_fd(fd);
            continue;
        }
        if (routing_client_add(id) != 0) {
            fprintf(stderr, "broker: routing_client_add(%d) başarısız\n", id);
            close_fd(fd);
            continue;
        }

        clients[id].in_use = 1;
        clients[id].fd = fd;
        printf("broker: istemci %d bağlandı (fd=%d)\n", id, fd);
    }
}

/*
 * İstemciden gelen veriyi okur.
 * GEÇİCİ (Adım 3): veri yalnızca okunup atılır. Okumak yine de şart:
 * okunmayan veri poll()'un sürekli POLLIN döndürmesine yol açar, ayrıca
 * bağlantının kapandığını read() == 0 ile anlarız.
 * Adım 4'te satır tamponu ve routing_handle_line() buraya gelecek.
 */
static void handle_readable(int id)
{
    char buf[4096];
    ssize_t n;

    do {
        n = read(clients[id].fd, buf, sizeof buf);
    } while (n == -1 && errno == EINTR);

    if (n > 0) {
        printf("broker: istemci %d: %zd byte alındı (henüz işlenmiyor)\n", id, n);
        return;
    }
    if (n == 0) {
        close_client(id);               /* karşı taraf bağlantıyı kapattı */
        return;
    }
    if (errno == EAGAIN || errno == EWOULDBLOCK) {
        return;                         /* şimdilik okunacak veri yok */
    }
    perror("read");                     /* ör. ECONNRESET */
    close_client(id);
}

/*
 * Ana olay döngüsü (tek thread).
 * Her turda izlenecek fd'lerin listesi baştan kurulur: [0] dinleyen socket,
 * sonrakiler bağlı istemciler. poll() bunlardan en az biri hazır olana kadar
 * bekler; böylece boşta CPU harcamadan hiçbir istemcide takılmadan çalışırız.
 */
static void event_loop(int listen_fd)
{
    struct pollfd pfds[MAX_CLIENTS + 1];
    int slot_of[MAX_CLIENTS + 1];       /* pfds indeksi -> client_id */

    for (;;) {
        int nfds = 0;

        pfds[nfds].fd = listen_fd;
        pfds[nfds].events = POLLIN;
        pfds[nfds].revents = 0;
        slot_of[nfds] = -1;
        nfds++;

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (clients[i].in_use) {
                pfds[nfds].fd = clients[i].fd;
                pfds[nfds].events = POLLIN;   /* POLLOUT Adım 5'te eklenecek */
                pfds[nfds].revents = 0;
                slot_of[nfds] = i;
                nfds++;
            }
        }

        /* Zaman aşımı -1: bir olay gelene kadar süresiz bekle. */
        int ready = poll(pfds, (nfds_t)nfds, -1);
        if (ready == -1) {
            if (errno == EINTR) {
                continue;               /* sinyal geldi: döngüyü yeniden kur */
            }
            perror("poll");
            return;
        }

        /* Önce mevcut istemciler (yeni kabul edilenler bu turun listesinde yok). */
        for (int k = 1; k < nfds; k++) {
            int id = slot_of[k];
            short re = pfds[k].revents;

            if (re == 0) {
                continue;
            }
            if (re & (POLLIN | POLLHUP)) {
                /* POLLHUP'ta da read() yapıyoruz: kapanmadan önce gönderilmiş
                 * son veri olabilir; read() == 0 kapanışı kesinleştirir. */
                handle_readable(id);
            } else if (re & (POLLERR | POLLNVAL)) {
                close_client(id);
            }
        }

        if (pfds[0].revents & POLLIN) {
            accept_clients(listen_fd);
        }
    }
}

int broker_run(const char *socket_path)
{
    if (routing_init() != 0) {
        fprintf(stderr, "broker: routing_init başarısız\n");
        return -1;
    }

    int listen_fd = create_listen_socket(socket_path);
    if (listen_fd == -1) {
        routing_shutdown();
        return -1;
    }

    printf("broker: %s dinleniyor\n", socket_path);
    fflush(stdout);

    /* Adım 6'ya kadar döngüden yalnızca poll() hatasıyla çıkılır;
     * Ctrl+C süreci doğrudan sonlandırır (temiz kapanış Adım 6'da). */
    event_loop(listen_fd);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].in_use) {
            close_client(i);
        }
    }
    close_fd(listen_fd);
    remove_socket_file(socket_path);
    routing_shutdown();
    return 0;
}
