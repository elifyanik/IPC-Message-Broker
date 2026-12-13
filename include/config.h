#ifndef CONFIG_H
#define CONFIG_H

/* Proje genelindeki sabit sınırlar (tüm ekip bu değerleri kullanır). */
#define MAX_CLIENTS        64     /* Aynı anda bağlı olabilecek istemci sayısı   */
#define MAX_TOPICS         128    /* Toplam topic sayısı                         */
#define MAX_TOPIC_LEN      64     /* Topic adının en fazla uzunluğu (byte)       */
#define MAX_MESSAGE_LEN    1024   /* PUB mesaj içeriğinin en fazla uzunluğu      */
#define MAX_OUT_QUEUE      65536  /* İstemci başına çıkış kuyruğu (byte)         */

/*
 * Bir komut satırının en fazla uzunluğu ('\n' hariç).
 * En uzun geçerli komut: "PUB " + topic + " " + mesaj.
 * Bundan uzun bir satır broker tarafından ERR MESSAGE_TOO_LONG ile reddedilir.
 */
#define MAX_LINE_LEN       (4 + MAX_TOPIC_LEN + 1 + MAX_MESSAGE_LEN)

#endif /* CONFIG_H */
