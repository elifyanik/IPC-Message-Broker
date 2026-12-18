#include "connection.hpp"

#include "config.hpp"
#include "routing.hpp"

namespace {

/*
 * Tam bir satırı ('\n' çıkarılmış) routing'e teslim eder.
 * Satır sonu "\r\n" ise (ör. telnet, Windows istemcileri) '\r' de atılır;
 * uzunluk kontrolü '\r' atıldıktan sonra yapılır.
 */
void deliver_line(int id, std::string_view line)
{
    if (!line.empty() && line.back() == '\r') {
        line.remove_suffix(1);
    }
    if (line.size() > MAX_LINE_LEN) {
        routing::line_too_long(id);
        return;
    }
    routing::handle_line(id, line);
}

// Tamponda tutulabilecek en uzun parça: MAX_LINE_LEN + olası '\r'.
constexpr std::size_t MAX_BUFFERED = MAX_LINE_LEN + 1;

} // namespace

/*
 * Gelen veriyi satırlara böler. data, broker'ın read() tamponuna bakan bir
 * görünümdür (kopya değil); döngünün her turunda işlenen kısım baştan
 * kesilir (remove_prefix), veri bitene kadar devam edilir.
 *
 * Üç durum:
 *  1) discarding: aşırı uzun satırın devamı. '\n'e kadar her şey atılır.
 *  2) '\n' yok: satır yarım. Tampona eklenir; sınırı aşarsa hata bir kez
 *     bildirilir, tampon boşaltılır ve discarding moduna geçilir.
 *  3) '\n' var: tampon + bu parça = tam satır, routing'e verilir.
 *     Tampon boşsa (en sık durum) satır doğrudan read() tamponundan
 *     verilir, hiç kopyalama yapılmaz.
 *
 * Aşırı uzun satır bağlantıyı kapatmaz: istemci ERR MESSAGE_TOO_LONG alır
 * ve sonraki komutlarına devam edebilir.
 */
void Connection::process_input(int id, std::string_view data)
{
    while (!data.empty()) {
        std::size_t nl = data.find('\n');

        // 1) Reddedilmiş uzun satırın devamı: atla.
        if (discarding) {
            if (nl == std::string_view::npos) {
                return;                         // satır hâlâ bitmedi, hepsi atılır
            }
            data.remove_prefix(nl + 1);         // '\n' dahil at, normal moda dön
            discarding = false;
            continue;
        }

        // 2) Satır sonu yok: biriktir.
        if (nl == std::string_view::npos) {
            if (inbuf.size() + data.size() > MAX_BUFFERED) {
                routing::line_too_long(id);
                inbuf.clear();
                discarding = true;
            } else {
                inbuf.append(data);
            }
            return;
        }

        // 3) Tam satır.
        std::string_view segment = data.substr(0, nl);
        data.remove_prefix(nl + 1);

        if (inbuf.empty()) {
            deliver_line(id, segment);          // kopyasız yol
            continue;
        }
        if (inbuf.size() + segment.size() > MAX_BUFFERED) {
            routing::line_too_long(id);         // birleştirmeye gerek yok
        } else {
            inbuf.append(segment);
            deliver_line(id, inbuf);
        }
        inbuf.clear();
    }
}

void Connection::reset() noexcept
{
    fd.reset();
    inbuf.clear();
    discarding = false;
}
