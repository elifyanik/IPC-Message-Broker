/*
 * GEÇİCİ STUB — Üye 2'nin gerçek modülü hazır olana kadar broker'ı
 * derleyip test edebilmek için. Topic/abonelik mantığı YOK:
 * her satırı "ECHO <satır>" olarak aynı istemciye geri kuyruklar.
 * Çıkış yazımı Adım 5'te geleceği için çağrılar stderr'e de loglanır.
 */
#include <array>
#include <iostream>
#include <string>
#include <string_view>

#include "config.hpp"
#include "routing.hpp"

namespace {

struct ClientQueue {
    std::string out;            // yazılmayı bekleyen veri
    bool        overflow = false;
};

std::array<ClientQueue, MAX_CLIENTS> queues;

void enqueue(int id, std::string_view s)
{
    ClientQueue& q = queues[id];
    if (q.out.size() + s.size() > MAX_OUT_QUEUE) {  // Taşma: işaretle, veriyi alma
        q.overflow = true;
        return;
    }
    q.out.append(s);
}

} // namespace

namespace routing {

bool init() { return true; }
void shutdown() {}

bool client_add(int id)
{
    queues[id] = ClientQueue{};
    return true;
}

void client_remove(int id) { queues[id] = ClientQueue{}; }

void handle_line(int id, std::string_view line)
{
    std::cerr << "stub: istemci " << id << " satır: \"" << line << "\"\n";
    std::string reply = "ECHO ";
    reply.append(line);
    reply.push_back('\n');
    enqueue(id, reply);
}

void line_too_long(int id)
{
    std::cerr << "stub: istemci " << id << " line_too_long\n";
    enqueue(id, "ERR MESSAGE_TOO_LONG\n");
}

std::string_view pending(int id) { return queues[id].out; }

void consume(int id, std::size_t n) { queues[id].out.erase(0, n); }

bool overflowed(int id) { return queues[id].overflow; }

} // namespace routing
