#ifndef CONFIG_HPP
#define CONFIG_HPP

#include <cstddef>

/*
 * Proje genelindeki sabit sınırlar (tüm ekip bu değerleri kullanır).
 * #define yerine constexpr: tipi belli, kapsamı belli, hata ayıklayıcıda görünür.
 * "inline" sayesinde başlık birden fazla .cpp'ye dahil edilse de tek tanım olur.
 *
 * MAX_CLIENTS int: client_id (slot numarası) int olduğu için karşılaştırmalarda
 * işaretli/işaretsiz karışıklığı olmasın. Byte boyutları std::size_t.
 */
inline constexpr int         MAX_CLIENTS     = 64;     // Aynı anda bağlı istemci sayısı
inline constexpr int         MAX_TOPICS      = 128;    // Toplam topic sayısı
inline constexpr std::size_t MAX_TOPIC_LEN   = 64;     // Topic adının en fazla uzunluğu (byte)
inline constexpr std::size_t MAX_MESSAGE_LEN = 1024;   // PUB mesaj içeriğinin en fazla uzunluğu
inline constexpr std::size_t MAX_OUT_QUEUE   = 65536;  // İstemci başına çıkış kuyruğu (byte)

/*
 * Bir komut satırının en fazla uzunluğu ('\n' hariç).
 * En uzun geçerli komut: "PUB " + topic + " " + mesaj.
 * Bundan uzun bir satır broker tarafından ERR MESSAGE_TOO_LONG ile reddedilir.
 */
inline constexpr std::size_t MAX_LINE_LEN = 4 + MAX_TOPIC_LEN + 1 + MAX_MESSAGE_LEN;

#endif // CONFIG_HPP
