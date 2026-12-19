#include "client.hpp"
#include "config.hpp"

#include <sys/socket.h>
#include <sys/un.h>
#include <fcntl.h>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <system_error>
#include <utility>

void Client::connect(const std::string& socket_path)
{
    disconnect();

    sockaddr_un address{};
    address.sun_family = AF_UNIX;

    if (socket_path.empty() ||
        socket_path.size() >= sizeof(address.sun_path) ||
        socket_path.find('\0') != std::string::npos) {
        throw std::invalid_argument("Invalid socket path");
    }

    std::memcpy(address.sun_path,
                socket_path.c_str(),
                socket_path.size() + 1);

    // SOCK_CLOEXEC ve MSG_NOSIGNAL Linux'a özgü; macOS'ta da derlensin diye
    // aynı davranış fcntl() ve SO_NOSIGPIPE ile sağlanıyor.
#ifdef SOCK_CLOEXEC
    UniqueFd fd(::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0));
#else
    UniqueFd fd(::socket(AF_UNIX, SOCK_STREAM, 0));
#endif

    if (!fd.valid()) {
        throw std::system_error(
            errno, std::generic_category(), "socket");
    }

#ifndef SOCK_CLOEXEC
    if (::fcntl(fd.get(), F_SETFD, FD_CLOEXEC) == -1) {
        throw std::system_error(
            errno, std::generic_category(), "fcntl");
    }
#endif

#ifdef SO_NOSIGPIPE
    int on = 1;
    if (::setsockopt(fd.get(), SOL_SOCKET, SO_NOSIGPIPE,
                     &on, sizeof(on)) == -1) {
        throw std::system_error(
            errno, std::generic_category(), "setsockopt");
    }
#endif

    if (::connect(fd.get(),
                  reinterpret_cast<sockaddr*>(&address),
                  sizeof(address)) == -1) {
        throw std::system_error(
            errno, std::generic_category(), "connect");
    }

    socket_ = std::move(fd);
}

void Client::disconnect() noexcept
{
    socket_.reset();
    receive_buffer_.clear();
}

bool Client::is_connected() const noexcept
{
    return socket_.valid();
}

void Client::subscribe(const std::string& topic)
{
    send_line("SUB " + topic);
}

void Client::unsubscribe(const std::string& topic)
{
    send_line("UNSUB " + topic);
}

void Client::publish(const std::string& topic,
                     const std::string& message)
{
    send_line("PUB " + topic + " " + message);
}

void Client::send_line(const std::string& line)
{
    if (!is_connected()) {
        throw std::runtime_error("Client is not connected");
    }

    if (line.empty() ||
        line.find('\n') != std::string::npos ||
        line.find('\r') != std::string::npos ||
        line.find('\0') != std::string::npos) {
        throw std::invalid_argument("Invalid command line");
    }

    if (line.size() > MAX_LINE_LEN) {
        throw std::length_error("Command line is too long");
    }

    const std::string data = line + "\n";
    std::size_t total_sent = 0;

    while (total_sent < data.size()) {
        ssize_t sent = ::send(
            socket_.get(),
            data.data() + total_sent,
            data.size() - total_sent,
#ifdef MSG_NOSIGNAL
            MSG_NOSIGNAL);
#else
            0);
#endif

        if (sent < 0) {
            if (errno == EINTR) {
                continue;
            }

            int error = errno;
            disconnect();

            throw std::system_error(
                error, std::generic_category(), "send");
        }

        if (sent == 0) {
            disconnect();
            throw std::runtime_error("Connection closed during send");
        }

        total_sent += static_cast<std::size_t>(sent);
    }
}

std::string Client::receive_line()
{
    if (!is_connected()) {
        throw std::runtime_error("Client is not connected");
    }

    while (true) {
        const auto newline = receive_buffer_.find('\n');

        if (newline != std::string::npos) {
            if (newline > MAX_LINE_LEN) {
                disconnect();
                throw std::length_error("Response line is too long");
            }

            std::string line = receive_buffer_.substr(0, newline);
            receive_buffer_.erase(0, newline + 1);
            return line;
        }

        if (receive_buffer_.size() > MAX_LINE_LEN) {
            disconnect();
            throw std::length_error("Response line is too long");
        }

        char buffer[4096];

        ssize_t received = ::recv(
            socket_.get(),
            buffer,
            sizeof(buffer),
            0);

        if (received < 0) {
            if (errno == EINTR) {
                continue;
            }

            int error = errno;
            disconnect();

            throw std::system_error(
                error, std::generic_category(), "recv");
        }

        if (received == 0) {
            disconnect();
            throw std::runtime_error("Broker closed the connection");
        }

        receive_buffer_.append(
            buffer, static_cast<std::size_t>(received));
    }
}
