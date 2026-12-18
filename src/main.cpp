#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <string_view>

#include "broker.hpp"

namespace {

/*
 * Kapanış bayrağı. Sinyal işleyici ile ana döngü arasındaki TEK ortak veri.
 *  - sig_atomic_t: tek adımda okunup yazılabilen tamsayı; işleyici yazarken
 *    döngü "yarım" bir değer göremez.
 *  - volatile: derleyici döngüde değeri bir kez okuyup önbelleğe almasın,
 *    her kontrolde bellekten yeniden okusun.
 */
volatile std::sig_atomic_t g_stop = 0;

/*
 * SIGINT/SIGTERM işleyicisi. İşleyici, ana kod herhangi bir noktadayken
 * (ör. malloc'un ortasında) çalışabilir; bu yüzden burada yalnızca bayrak
 * set edilir: C++ nesnesi, std::cout, bellek ayırma YOK. Asıl temizliği
 * ana döngü bayrağı görünce normal akışta yapar.
 */
extern "C" void on_stop_signal(int /*signo*/)
{
    g_stop = 1;
}

/*
 * Sinyal işleyicilerini kurar.
 *
 * sigaction(), signal()'in taşınabilir ve davranışı tam tanımlı halidir:
 * işleyici çalışırken hangi sinyallerin bloklanacağını (sa_mask) ve
 * bayrakları (sa_flags) açıkça belirleriz.
 *
 * sa_flags = 0, yani SA_RESTART YOK: sinyal geldiğinde poll() "yeniden
 * başlatılmaz", -1/EINTR ile döner. Döngü uyanır ve bayrağı görür.
 * SA_RESTART olsaydı çekirdek poll()'u sessizce yeniden başlatabilir,
 * broker bir sonraki olaya kadar uyumaya devam ederdi.
 */
bool install_signal_handlers()
{
    struct sigaction sa{};
    sa.sa_handler = on_stop_signal;
    sa.sa_flags   = 0;
    if (sigemptyset(&sa.sa_mask) == -1) {
        std::cerr << "sigemptyset: " << std::strerror(errno) << '\n';
        return false;
    }
    // İşleyici çalışırken diğer kapanış sinyali de bloklansın.
    if (sigaddset(&sa.sa_mask, SIGINT) == -1 || sigaddset(&sa.sa_mask, SIGTERM) == -1) {
        std::cerr << "sigaddset: " << std::strerror(errno) << '\n';
        return false;
    }
    if (sigaction(SIGINT, &sa, nullptr) == -1) {
        std::cerr << "sigaction(SIGINT): " << std::strerror(errno) << '\n';
        return false;
    }
    if (sigaction(SIGTERM, &sa, nullptr) == -1) {
        std::cerr << "sigaction(SIGTERM): " << std::strerror(errno) << '\n';
        return false;
    }

    /*
     * SIGPIPE: bağlantısı kopmuş bir istemciye write() yapılırsa çekirdek
     * varsayılan olarak SIGPIPE gönderir ve süreç ÖLÜR. Tek bir istemcinin
     * kopması tüm broker'ı düşürmemeli: SIG_IGN ile yok sayıyoruz; write()
     * bunun yerine -1/EPIPE döner ve o istemciyi normal yoldan kapatırız.
     */
    struct sigaction ign{};
    ign.sa_handler = SIG_IGN;
    ign.sa_flags   = 0;
    if (sigemptyset(&ign.sa_mask) == -1) {
        std::cerr << "sigemptyset: " << std::strerror(errno) << '\n';
        return false;
    }
    if (sigaction(SIGPIPE, &ign, nullptr) == -1) {
        std::cerr << "sigaction(SIGPIPE): " << std::strerror(errno) << '\n';
        return false;
    }
    return true;
}

void usage(const char* prog)
{
    std::cerr << "Kullanım: " << prog << " --socket <yol>\n";
}

} // namespace

int main(int argc, char* argv[])
{
    std::string_view socket_path;

    // Basit argüman ayrıştırma: yalnızca "--socket <yol>" kabul edilir.
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--socket" && i + 1 < argc) {
            socket_path = argv[++i];
        } else {
            usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    if (socket_path.empty()) {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    // Log satırları dosyaya/boruya yönlendirildiğinde de hemen görünsün:
    // stdout'u satır tamponlu yap. (std::cout varsayılan olarak stdio ile
    // senkron olduğu için bu ayar onu da etkiler.)
    if (std::setvbuf(stdout, nullptr, _IOLBF, 0) != 0) {
        std::cerr << "broker: setvbuf başarısız\n";
    }

    // Sinyaller socket açılmadan ÖNCE kurulur: böylece socket dosyası
    // oluştuktan sonra gelen her Ctrl+C temiz kapanışla sonuçlanır.
    if (!install_signal_handlers()) {
        return EXIT_FAILURE;
    }

    // Broker nesnesi bu blokta yaşar; run() bitince yıkıcısı tüm fd'leri
    // kapatır, routing'i kapatır ve socket dosyasını siler (unlink).
    Broker broker{std::string(socket_path)};
    return broker.run(g_stop) ? EXIT_SUCCESS : EXIT_FAILURE;
}
