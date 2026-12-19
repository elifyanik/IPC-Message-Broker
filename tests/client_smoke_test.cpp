#include "client.hpp"

#include <iostream>
#include <stdexcept>
#include <string>

void expect_equal(const std::string& actual,
                  const std::string& expected)
{
    if (actual != expected) {
        throw std::runtime_error(
            "Expected: " + expected + " | Received: " + actual);
    }

    std::cout << "[PASS] " << actual << '\n';
}

int main(int argc, char* argv[])
{
    try {
        const std::string path = argc > 1
            ? argv[1]
            : "/tmp/ipc_broker_test.sock";

        Client subscriber;
        Client publisher;

        subscriber.connect(path);
        publisher.connect(path);

        std::cout << "[PASS] Both clients connected\n";

        subscriber.subscribe("weather");

        expect_equal(
            subscriber.receive_line(),
            "OK SUB weather");

        publisher.publish("weather", "25 derece");

        expect_equal(
            publisher.receive_line(),
            "OK PUB weather");

        expect_equal(
            subscriber.receive_line(),
            "MSG weather 25 derece");

        subscriber.unsubscribe("weather");

        expect_equal(
            subscriber.receive_line(),
            "OK UNSUB weather");

        publisher.send_line("INVALID");

        expect_equal(
            publisher.receive_line(),
            "ERR INVALID_COMMAND");

        subscriber.disconnect();
        publisher.disconnect();

        if (subscriber.is_connected() ||
            publisher.is_connected()) {
            throw std::runtime_error("Disconnect failed");
        }

        std::cout << "[PASS] Both clients disconnected\n";
        std::cout << "\nAll SDK smoke tests passed.\n";

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[FAIL] " << error.what() << '\n';
        return 1;
    }
}
