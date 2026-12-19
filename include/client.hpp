#ifndef CLIENT_HPP
#define CLIENT_HPP

#include "unique_fd.hpp"
#include <string>

class Client {
public:
    Client() = default;
    ~Client() = default;

    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    void connect(const std::string& socket_path);
    void disconnect() noexcept;

    bool is_connected() const noexcept;

    void subscribe(const std::string& topic);
    void unsubscribe(const std::string& topic);

    void publish(const std::string& topic,
                 const std::string& message);

    void send_line(const std::string& line);
    std::string receive_line();

private:
    UniqueFd socket_;
    std::string receive_buffer_;
};

#endif // CLIENT_HPP
