#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "broker.h"

static void usage(const char *prog)
{
    fprintf(stderr, "Kullanım: %s --socket <yol>\n", prog);
}

int main(int argc, char *argv[])
{
    const char *socket_path = NULL;

    /* Basit argüman ayrıştırma: yalnızca "--socket <yol>" kabul edilir. */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--socket") == 0 && i + 1 < argc) {
            socket_path = argv[++i];
        } else {
            usage(argv[0]);
            return EXIT_FAILURE;
        }
    }

    if (socket_path == NULL || socket_path[0] == '\0') {
        usage(argv[0]);
        return EXIT_FAILURE;
    }

    /* Log satırları dosyaya/boruya yönlendirildiğinde de hemen görünsün:
     * stdout'u satır tamponlu yap. */
    if (setvbuf(stdout, NULL, _IOLBF, 0) != 0) {
        fprintf(stderr, "broker: setvbuf başarısız\n");
    }

    return broker_run(socket_path) == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
