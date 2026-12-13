#include <stdio.h>
#include "broker.h"
#include "routing.h"

/*
 * Adım 1: yalnızca iskelet. Soket kurulumu (Adım 2) ve poll() olay
 * döngüsü (Adım 3) sonraki adımlarda buraya eklenecek.
 */
int broker_run(const char *socket_path)
{
    if (routing_init() != 0) {
        fprintf(stderr, "broker: routing_init başarısız\n");
        return -1;
    }

    printf("broker: socket yolu = %s (henüz dinlemiyor)\n", socket_path);

    routing_shutdown();
    return 0;
}
