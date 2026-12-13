/*
 * GEÇİCİ STUB — Üye 2'nin gerçek modülü hazır olana kadar broker'ı
 * derleyip test edebilmek için. Topic/abonelik mantığı YOK:
 * her satırı "ECHO <satır>" olarak aynı istemciye geri kuyruklar.
 */
#include <string.h>
#include <stdio.h>
#include "config.h"
#include "routing.h"

static char   out_buf[MAX_CLIENTS][MAX_OUT_QUEUE];
static size_t out_len[MAX_CLIENTS];
static int    out_overflow[MAX_CLIENTS];

static void enqueue(int id, const char *s)
{
    size_t n = strlen(s);
    if (out_len[id] + n > MAX_OUT_QUEUE) {   /* Taşma: işaretle, veriyi alma */
        out_overflow[id] = 1;
        return;
    }
    memcpy(out_buf[id] + out_len[id], s, n);
    out_len[id] += n;
}

int  routing_init(void) { return 0; }
void routing_shutdown(void) { }

int routing_client_add(int id)
{
    out_len[id] = 0;
    out_overflow[id] = 0;
    return 0;
}

void routing_client_remove(int id)
{
    out_len[id] = 0;
    out_overflow[id] = 0;
}

void routing_handle_line(int id, const char *line)
{
    char reply[MAX_LINE_LEN + 16];
    snprintf(reply, sizeof reply, "ECHO %s\n", line);
    enqueue(id, reply);
}

void routing_line_too_long(int id) { enqueue(id, "ERR MESSAGE_TOO_LONG\n"); }

size_t routing_pending(int id, const char **data)
{
    *data = out_buf[id];
    return out_len[id];
}

void routing_consume(int id, size_t n)
{
    /* Basit ama yeterli: kalan veriyi başa kaydır. */
    memmove(out_buf[id], out_buf[id] + n, out_len[id] - n);
    out_len[id] -= n;
}

int routing_overflowed(int id) { return out_overflow[id]; }
