#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

#include "broker.hpp"

namespace {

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

    // Broker nesnesi bu blokta yaşar; run() bitince yıkıcısı tüm fd'leri
    // kapatır ve socket dosyasını siler.
    Broker broker{std::string(socket_path)};
    return broker.run() ? EXIT_SUCCESS : EXIT_FAILURE;
}
