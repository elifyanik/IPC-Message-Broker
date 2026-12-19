#include "client.hpp"
#include "config.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

using Clock = std::chrono::steady_clock;

double percentile(
    const std::vector<double>& sorted,
    double p
)
{
    const std::size_t index =
        static_cast<std::size_t>(
            std::ceil(p * sorted.size())
        ) - 1;

    return sorted.at(index);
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

    constexpr int message_count = 10000;
    constexpr int warmup_count = 500;
    constexpr int repetitions = 3;

    const std::string topic = "benchmark-latency";

    try {
        Client publisher;
        Client subscriber;

        publisher.connect(socket_path);
        subscriber.connect(socket_path);

        subscriber.subscribe(topic);

        if (subscriber.receive_line() !=
            "OK SUB " + topic) {
            throw std::runtime_error(
                "Subscription failed"
            );
        }

        std::cout
            << "message_size_bytes,run,messages,"
            << "min_us,mean_us,p50_us,p95_us,"
            << "p99_us,max_us,delivery_rate_pct\n";

        std::cout << std::fixed
                  << std::setprecision(3);

        for (const auto size : message_sizes) {

            for (int run = 1;
                 run <= repetitions;
                 ++run) {

                std::vector<double> latencies;

                latencies.reserve(message_count);

                for (int i = 0;
                     i < warmup_count + message_count;
                     ++i) {

                    std::string payload =
                        std::to_string(i) + ":";

                    payload.resize(size, 'x');

                    const std::string expected =
                        "MSG " + topic + " " + payload;

                    const auto start = Clock::now();

                    publisher.publish(topic, payload);

                    const std::string received =
                        subscriber.receive_line();

                    const auto end = Clock::now();

                    const std::string response =
                        publisher.receive_line();

                    if (response != "OK PUB " + topic) {
                        throw std::runtime_error(
                            "Publish failed: " + response
                        );
                    }

                    if (received != expected) {
                        throw std::runtime_error(
                            "Message integrity failure"
                        );
                    }

                    if (i >= warmup_count) {

                        const double latency =
                            std::chrono::duration<
                                double,
                                std::micro
                            >(end - start).count();

                        latencies.push_back(latency);
                    }
                }

                std::sort(
                    latencies.begin(),
                    latencies.end()
                );

                const double mean =
                    std::accumulate(
                        latencies.begin(),
                        latencies.end(),
                        0.0
                    ) / latencies.size();

                const double delivery_rate =
                    100.0 * latencies.size()
                    / message_count;

                std::cout
                    << size << ','
                    << run << ','
                    << latencies.size() << ','
                    << latencies.front() << ','
                    << mean << ','
                    << percentile(latencies, 0.50) << ','
                    << percentile(latencies, 0.95) << ','
                    << percentile(latencies, 0.99) << ','
                    << latencies.back() << ','
                    << delivery_rate
                    << std::endl;

                std::cerr
                    << "[INFO] Completed "
                    << size << " bytes, run "
                    << run << '/'
                    << repetitions
                    << '\n';
            }
        }

        subscriber.unsubscribe(topic);

        if (subscriber.receive_line() !=
            "OK UNSUB " + topic) {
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
