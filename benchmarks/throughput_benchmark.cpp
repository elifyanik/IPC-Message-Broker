#include "client.hpp"

#include <algorithm>
#include <chrono>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;

constexpr int BATCH_SIZE = 32;

const std::string TOPIC = "benchmark-throughput";

void transfer_messages(
    Client& publisher,
    Client& subscriber,
    std::size_t message_size,
    int message_count
)
{
    for (int offset = 0;
         offset < message_count;
         offset += BATCH_SIZE) {

        const int batch_count = std::min(
            BATCH_SIZE,
            message_count - offset
        );

        std::vector<std::string> payloads;
        payloads.reserve(batch_count);

        // Prepare and publish a batch.
        for (int i = 0; i < batch_count; ++i) {

            std::string payload =
                std::to_string(offset + i) + ":";

            payload.resize(message_size, 'x');

            payloads.push_back(payload);

            publisher.publish(TOPIC, payload);
        }

        // Verify publisher acknowledgements.
        for (int i = 0; i < batch_count; ++i) {

            const std::string response =
                publisher.receive_line();

            if (response != "OK PUB " + TOPIC) {
                throw std::runtime_error(
                    "Publish failed: " + response
                );
            }
        }

        // Verify subscriber deliveries.
        for (int i = 0; i < batch_count; ++i) {

            const std::string expected =
                "MSG " + TOPIC + " " + payloads[i];

            const std::string received =
                subscriber.receive_line();

            if (received != expected) {
                throw std::runtime_error(
                    "Message integrity failure"
                );
            }
        }
    }
}

int main(int argc, char* argv[])
{
    if (argc != 2) {
        std::cerr
            << "Usage: " << argv[0]
            << " <socket_path>\n";

        return 1;
    }

    const std::string socket_path = argv[1];

    const std::vector<std::size_t> message_sizes = {
        16, 64, 256, 512, 1024
    };

    constexpr int message_count = 100000;
    constexpr int warmup_count = 1000;
    constexpr int repetitions = 3;

    try {
        Client publisher;
        Client subscriber;

        publisher.connect(socket_path);
        subscriber.connect(socket_path);

        subscriber.subscribe(TOPIC);

        if (subscriber.receive_line() !=
            "OK SUB " + TOPIC) {

            throw std::runtime_error(
                "Subscription failed"
            );
        }

        std::cout
            << "message_size_bytes,run,messages,"
            << "batch_size,duration_s,"
            << "messages_per_second,"
            << "payload_mib_per_second,"
            << "delivery_rate_pct\n";

        std::cout << std::fixed
                  << std::setprecision(6);

        for (const auto size : message_sizes) {

            for (int run = 1;
                 run <= repetitions;
                 ++run) {

                transfer_messages(
                    publisher,
                    subscriber,
                    size,
                    warmup_count
                );

                const auto start = Clock::now();

                transfer_messages(
                    publisher,
                    subscriber,
                    size,
                    message_count
                );

                const auto end = Clock::now();

                const double seconds =
                    std::chrono::duration<double>(
                        end - start
                    ).count();

                const double messages_per_second =
                    message_count / seconds;

                const double payload_mib_per_second =
                    (static_cast<double>(message_count)
                     * size)
                    / (1024.0 * 1024.0)
                    / seconds;

                std::cout
                    << size << ','
                    << run << ','
                    << message_count << ','
                    << BATCH_SIZE << ','
                    << seconds << ','
                    << messages_per_second << ','
                    << payload_mib_per_second << ','
                    << 100.0
                    << std::endl;

                std::cerr
                    << "[INFO] Completed "
                    << size << " bytes, run "
                    << run << '/'
                    << repetitions
                    << '\n';
            }
        }

        subscriber.unsubscribe(TOPIC);

        if (subscriber.receive_line() !=
            "OK UNSUB " + TOPIC) {

            throw std::runtime_error(
                "Unsubscription failed"
            );
        }

        publisher.disconnect();
        subscriber.disconnect();

        return 0;

    } catch (const std::exception& error) {

        std::cerr
            << "[ERROR] "
            << error.what()
            << '\n';

        return 1;
    }
}
