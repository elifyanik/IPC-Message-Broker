#include "client.hpp"

#include <iostream>
#include <string>
#include <exception>

int main(int argc, char* argv[])
{
    if (argc != 3) {
        std::cerr
            << "Usage: " << argv[0]
            << " <socket_path> <topic>\n";

        return 1;
    }

    const std::string socket_path = argv[1];
    const std::string topic = argv[2];

    try {
        Client client;

        client.connect(socket_path);
        client.subscribe(topic);

        const std::string response = client.receive_line();

        if (response != "OK SUB " + topic) {
            std::cerr << "[ERROR] " << response << '\n';
            return 1;
        }

        std::cout << "[SUCCESS] Subscribed to: "
                  << topic << std::endl;

        std::cout << "Waiting for messages (Ctrl+C to stop)..."
                  << std::endl;

        while (true) {
            const std::string line = client.receive_line();

            if (line.rfind("MSG ", 0) == 0) {
                std::cout << "[RECEIVED] "
                          << line.substr(4) << std::endl;
            } else {
                std::cout << "[BROKER] "
                          << line << std::endl;
            }
        }

    } catch (const std::exception& error) {
        std::cerr << "[ERROR] " << error.what() << '\n';
        return 1;
    }
}
