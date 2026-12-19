#include "client.hpp"

#include <iostream>
#include <string>
#include <exception>

int main(int argc, char* argv[])
{
    if (argc < 4) {
        std::cerr
            << "Usage: " << argv[0]
            << " <socket_path> <topic> <message>\n";

        return 1;
    }

    const std::string socket_path = argv[1];
    const std::string topic = argv[2];

    std::string message = argv[3];

    for (int i = 4; i < argc; ++i) {
        message += " ";
        message += argv[i];
    }

    try {
        Client client;

        client.connect(socket_path);
        client.publish(topic, message);

        const std::string response = client.receive_line();

        if (response != "OK PUB " + topic) {
            std::cerr << "[ERROR] " << response << '\n';
            return 1;
        }

        std::cout << "[SUCCESS] Message published\n";
        std::cout << "Topic: " << topic << '\n';
        std::cout << "Message: " << message << '\n';
        std::cout << "Broker response: " << response << '\n';

        client.disconnect();

        return 0;

    } catch (const std::exception& error) {
        std::cerr << "[ERROR] " << error.what() << '\n';
        return 1;
    }
}
