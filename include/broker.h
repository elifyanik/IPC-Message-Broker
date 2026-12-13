#ifndef BROKER_H
#define BROKER_H

/* Broker'ı başlatır ve kapanış sinyali gelene kadar olay döngüsünü çalıştırır.
 * Dönüş: 0 = temiz kapanış, -1 = başlatma hatası. */
int broker_run(const char *socket_path);

#endif /* BROKER_H */
