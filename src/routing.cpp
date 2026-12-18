#include "routing.hpp"
#include "config.hpp"

#include <array>
#include <cctype>
#include <cstddef>
#include <map>
#include <set>
#include <string>
#include <string_view>

namespace {

struct ClientState {
    bool connected = false;
    bool overflow = false;
    std::string out;
};

std::array<ClientState, MAX_CLIENTS> clients;
std::map<std::string, std::set<int>> subscribers;

bool valid_id(int id)
{
    return id >= 0 && id < MAX_CLIENTS;
}

bool active(int id)
{
    return valid_id(id) && clients[id].connected;
}

void enqueue(int id, std::string_view data)
{
    if (!active(id) || clients[id].overflow) {
        return;
    }

    ClientState& client = clients[id];
    if (data.size() > MAX_OUT_QUEUE - client.out.size()) {
        client.overflow = true;
        return;
    }
    client.out.append(data.data(), data.size());
}

void reply(int id, std::string_view message)
{
    enqueue(id, message);
}

bool valid_topic(std::string_view topic)
{
    if (topic.empty() || topic.size() > MAX_TOPIC_LEN) {
        return false;
    }
    for (char c : topic) {
        const bool valid = (c >= 'a' && c <= 'z') ||
                           (c >= 'A' && c <= 'Z') ||
                           (c >= '0' && c <= '9') ||
                           c == '_' || c == '-' || c == '.';
        if (!valid) {
            return false;
        }
    }
    return true;
}

void remove_client_subscriptions(int id)
{
    for (auto it = subscribers.begin(); it != subscribers.end();) {
        it->second.erase(id);
        if (it->second.empty()) {
            it = subscribers.erase(it);
        } else {
            ++it;
        }
    }
}

void handle_sub(int id, std::string_view topic)
{
    if (!valid_topic(topic)) {
        reply(id, "ERR INVALID_COMMAND\n");
        return;
    }
    const std::string topic_name(topic);
    auto found = subscribers.find(topic_name);
    if (found == subscribers.end() && subscribers.size() >= MAX_TOPICS) {
        reply(id, "ERR TOPIC_LIMIT\n");
        return;
    }
    subscribers[topic_name].insert(id);  // set: duplicate subscription yok
    reply(id, "OK SUB " + topic_name + "\n");
}

void handle_unsub(int id, std::string_view topic)
{
    if (!valid_topic(topic)) {
        reply(id, "ERR INVALID_COMMAND\n");
        return;
    }
    const std::string topic_name(topic);
    auto it = subscribers.find(topic_name);
    if (it != subscribers.end()) {
        it->second.erase(id);
        if (it->second.empty()) {
            subscribers.erase(it);
        }
    }
    reply(id, "OK UNSUB " + topic_name + "\n");
}

void handle_pub(int id, std::string_view arguments)
{
    const auto separator = arguments.find(' ');
    if (separator == std::string_view::npos) {
        reply(id, "ERR INVALID_COMMAND\n");
        return;
    }
    const std::string_view topic = arguments.substr(0, separator);
    const std::string_view payload = arguments.substr(separator + 1);
    if (!valid_topic(topic) || payload.empty()) {
        reply(id, "ERR INVALID_COMMAND\n");
        return;
    }
    if (payload.size() > MAX_MESSAGE_LEN) {
        reply(id, "ERR MESSAGE_TOO_LONG\n");
        return;
    }
    const std::string topic_name(topic);
    const auto it = subscribers.find(topic_name);
    if (it != subscribers.end()) {
        std::string message = "MSG " + topic_name + " ";
        message.append(payload.data(), payload.size());
        message.push_back('\n');
        for (int subscriber_id : it->second) {
            enqueue(subscriber_id, message);
        }
    }
    reply(id, "OK PUB " + topic_name + "\n");
}

} // namespace

namespace routing {

bool init()
{
    subscribers.clear();
    for (auto& client : clients) {
        client = ClientState{};
    }
    return true;
}

void shutdown()
{
    subscribers.clear();
    for (auto& client : clients) {
        client = ClientState{};
    }
}

bool client_add(int client_id)
{
    if (!valid_id(client_id) || clients[client_id].connected) {
        return false;
    }
    clients[client_id] = ClientState{};
    clients[client_id].connected = true;
    return true;
}

void client_remove(int client_id)
{
    if (!active(client_id)) {
        return;
    }
    remove_client_subscriptions(client_id);
    clients[client_id] = ClientState{};
}

void handle_line(int client_id, std::string_view line)
{
    if (!active(client_id)) {
        return;
    }
    if (line.size() > MAX_LINE_LEN) {
        line_too_long(client_id);
        return;
    }
    if (line.substr(0, 4) == "SUB ") {
        handle_sub(client_id, line.substr(4));
    } else if (line.substr(0, 6) == "UNSUB ") {
        handle_unsub(client_id, line.substr(6));
    } else if (line.substr(0, 4) == "PUB ") {
        handle_pub(client_id, line.substr(4));
    } else {
        reply(client_id, "ERR INVALID_COMMAND\n");
    }
}

void line_too_long(int client_id)
{
    reply(client_id, "ERR MESSAGE_TOO_LONG\n");
}

std::string_view pending(int client_id)
{
    if (!active(client_id)) {
        return {};
    }
    return clients[client_id].out;
}

void consume(int client_id, std::size_t n)
{
    if (!active(client_id)) {
        return;
    }
    std::string& out = clients[client_id].out;
    if (n >= out.size()) {
        out.clear();
    } else {
        out.erase(0, n);
    }
}

bool overflowed(int client_id)
{
    return active(client_id) && clients[client_id].overflow;
}

} // namespace routing
