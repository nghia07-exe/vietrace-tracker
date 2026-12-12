#include "net/TcpSocket.hpp"

#include <cstring>
#include <stdexcept>

#ifndef _WIN32
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace vietrace {

namespace {

int lastSocketError() {
#ifdef _WIN32
    return WSAGetLastError();
#else
    return errno;
#endif
}

void closeNativeSocket(NativeSocket fd) noexcept {
    if (fd == kInvalidSocket) return;
#ifdef _WIN32
    ::closesocket(fd);
#else
    ::close(fd);
#endif
}

} // namespace

TcpSocket::~TcpSocket() noexcept {
    close();
}

TcpSocket::TcpSocket(TcpSocket&& other) noexcept : fd_(other.fd_) {
    other.fd_ = kInvalidSocket;
}

TcpSocket& TcpSocket::operator=(TcpSocket&& other) noexcept {
    if (this != &other) {
        close();
        fd_ = other.fd_;
        other.fd_ = kInvalidSocket;
    }
    return *this;
}

void TcpSocket::close() noexcept {
    if (fd_ != kInvalidSocket) {
        closeNativeSocket(fd_);
        fd_ = kInvalidSocket;
    }
}

void TcpSocket::setTimeouts(int recvTimeoutMs, int sendTimeoutMs) {
    if (!isValid()) return;
#ifdef _WIN32
    DWORD rcv = static_cast<DWORD>(recvTimeoutMs);
    DWORD snd = static_cast<DWORD>(sendTimeoutMs);
    setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&rcv), sizeof(rcv));
    setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&snd), sizeof(snd));
#else
    timeval rcv{recvTimeoutMs / 1000, (recvTimeoutMs % 1000) * 1000};
    timeval snd{sendTimeoutMs / 1000, (sendTimeoutMs % 1000) * 1000};
    setsockopt(fd_, SOL_SOCKET, SO_RCVTIMEO, &rcv, sizeof(rcv));
    setsockopt(fd_, SOL_SOCKET, SO_SNDTIMEO, &snd, sizeof(snd));
#endif
}

TcpSocket TcpSocket::connectTo(const std::string& host, uint16_t port, int timeoutMs) {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;

    addrinfo* result = nullptr;
    std::string portStr = std::to_string(port);
    int rc = getaddrinfo(host.c_str(), portStr.c_str(), &hints, &result);
    if (rc != 0 || result == nullptr) {
        throw std::runtime_error("getaddrinfo failed for " + host + ":" + portStr);
    }

    NativeSocket sock = kInvalidSocket;
    int connectErr = 0;
    for (addrinfo* ptr = result; ptr != nullptr; ptr = ptr->ai_next) {
        sock = ::socket(ptr->ai_family, ptr->ai_socktype, ptr->ai_protocol);
        if (sock == kInvalidSocket) continue;
        if (::connect(sock, ptr->ai_addr, static_cast<int>(ptr->ai_addrlen)) == 0) {
            break;
        }
        connectErr = lastSocketError();
        closeNativeSocket(sock);
        sock = kInvalidSocket;
    }
    freeaddrinfo(result);

    if (sock == kInvalidSocket) {
        throw std::runtime_error("Failed to connect to " + host + ":" + portStr +
                                 " (socket error " + std::to_string(connectErr) + ")");
    }

    TcpSocket wrapper(sock);
    wrapper.setTimeouts(timeoutMs, timeoutMs);
    return wrapper;
}

TcpSocket TcpSocket::bindAndListen(const std::string& host, uint16_t port, int backlog) {
    NativeSocket sock = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == kInvalidSocket) {
        throw std::runtime_error("socket() failed with error " + std::to_string(lastSocketError()));
    }

    TcpSocket server(sock);
    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port);
    if (host.empty() || host == "0.0.0.0") {
        addr.sin_addr.s_addr = INADDR_ANY;
    } else if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) != 1) {
        throw std::invalid_argument("Invalid IPv4 bind address: " + host);
    }

    if (::bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        throw std::runtime_error("bind() failed on " + host + ":" + std::to_string(port) +
                                 " (error " + std::to_string(lastSocketError()) + ")");
    }

    if (::listen(sock, backlog) != 0) {
        throw std::runtime_error("listen() failed (error " + std::to_string(lastSocketError()) + ")");
    }

    return server;
}

TcpSocket TcpSocket::acceptClient() const {
    if (!isValid()) {
        throw std::runtime_error("Cannot accept on invalid socket");
    }
    NativeSocket clientFd = ::accept(fd_, nullptr, nullptr);
    if (clientFd == kInvalidSocket) {
        throw std::runtime_error("accept() failed (error " + std::to_string(lastSocketError()) + ")");
    }
    return TcpSocket(clientFd);
}

void TcpSocket::sendAll(const uint8_t* data, size_t len) const {
    if (!isValid()) {
        throw std::runtime_error("Cannot send on invalid socket");
    }
    size_t sentTotal = 0;
    while (sentTotal < len) {
        int chunk = static_cast<int>(len - sentTotal);
        int sent = ::send(fd_, reinterpret_cast<const char*>(data + sentTotal), chunk, 0);
        if (sent <= 0) {
            throw std::runtime_error("send() failed (error " + std::to_string(lastSocketError()) + ")");
        }
        sentTotal += static_cast<size_t>(sent);
    }
}

void TcpSocket::sendAll(const std::string& data) const {
    sendAll(reinterpret_cast<const uint8_t*>(data.data()), data.size());
}

void TcpSocket::recvExact(uint8_t* buffer, size_t len) const {
    if (!isValid()) {
        throw std::runtime_error("Cannot recv on invalid socket");
    }
    size_t receivedTotal = 0;
    while (receivedTotal < len) {
        int chunk = static_cast<int>(len - receivedTotal);
        int n = ::recv(fd_, reinterpret_cast<char*>(buffer + receivedTotal), chunk, 0);
        if (n == 0) {
            throw std::runtime_error("Connection closed prematurely while reading stream");
        }
        if (n < 0) {
            throw std::runtime_error("recv() failed (error " + std::to_string(lastSocketError()) + ")");
        }
        receivedTotal += static_cast<size_t>(n);
    }
}

int TcpSocket::recvSome(uint8_t* buffer, size_t maxLen) const {
    if (!isValid()) {
        throw std::runtime_error("Cannot recv on invalid socket");
    }
    return ::recv(fd_, reinterpret_cast<char*>(buffer), static_cast<int>(maxLen), 0);
}

void TcpSocket::sendFramed(const uint8_t* data, size_t len) const {
    uint32_t netLen = htonl(static_cast<uint32_t>(len));
    sendAll(reinterpret_cast<const uint8_t*>(&netLen), sizeof(netLen));
    if (len > 0) {
        sendAll(data, len);
    }
}

std::vector<uint8_t> TcpSocket::recvFramed(size_t maxPayloadBytes) const {
    uint32_t netLen = 0;
    recvExact(reinterpret_cast<uint8_t*>(&netLen), sizeof(netLen));
    uint32_t payloadLen = ntohl(netLen);
    if (payloadLen > maxPayloadBytes) {
        throw std::runtime_error("Framed payload exceeds maximum allowed size: " +
                                 std::to_string(payloadLen));
    }
    std::vector<uint8_t> payload(payloadLen);
    if (payloadLen > 0) {
        recvExact(payload.data(), payloadLen);
    }
    return payload;
}

} // namespace vietrace
