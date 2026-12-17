#ifndef UNIQUE_FD_HPP
#define UNIQUE_FD_HPP

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <utility>

#include <unistd.h>

/*
 * UniqueFd — bir dosya tanımlayıcısının (fd) tek sahibi (RAII).
 *
 * Nesne yok olduğunda (kapsamdan çıkınca, hata yolunda erken return'de,
 * exception ile yığın açılırken) fd otomatik kapanır. Böylece her hata
 * dalında elle close() yazmayı unutup fd sızdırma riski ortadan kalkar.
 *
 *  - Kopyalanamaz: iki nesne aynı fd'yi kapatmaya çalışmasın (çift close).
 *  - Taşınabilir: sahiplik std::move ile başka nesneye devredilir,
 *    kaynak nesne -1 (boş) olur.
 */
class UniqueFd {
public:
    UniqueFd() noexcept = default;
    explicit UniqueFd(int fd) noexcept : fd_(fd) {}

    ~UniqueFd() { reset(); }

    UniqueFd(const UniqueFd&) = delete;
    UniqueFd& operator=(const UniqueFd&) = delete;

    UniqueFd(UniqueFd&& other) noexcept : fd_(other.release()) {}
    UniqueFd& operator=(UniqueFd&& other) noexcept
    {
        if (this != &other) {
            reset(other.release());
        }
        return *this;
    }

    int  get() const noexcept { return fd_; }
    bool valid() const noexcept { return fd_ != -1; }
    explicit operator bool() const noexcept { return valid(); }

    // Sahipliği bırakır: fd'yi döndürür ama kapatmaz.
    int release() noexcept { return std::exchange(fd_, -1); }

    // Eldeki fd'yi kapatır (varsa) ve yerine new_fd'yi alır.
    void reset(int new_fd = -1) noexcept
    {
        int old = std::exchange(fd_, new_fd);
        if (old == -1) {
            return;
        }
        // close() hatası raporlanır ama tekrar denenmez: Linux'ta close()
        // EINTR ile dönse bile fd zaten serbest bırakılmıştır; tekrar
        // close() başka bir thread/çağrının yeni açtığı fd'yi kapatabilir.
        // Yıkıcıdan çağrıldığı için exception atabilecek iostream yerine
        // fprintf kullanılır.
        if (::close(old) == -1) {
            std::fprintf(stderr, "close(%d): %s\n", old, std::strerror(errno));
        }
    }

private:
    int fd_ = -1;
};

#endif // UNIQUE_FD_HPP
