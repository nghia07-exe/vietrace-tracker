#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
using NativeSocket = SOCKET;
constexpr NativeSocket kInvalidSocket = INVALID_SOCKET;
#else
using NativeSocket = int;
constexpr NativeSocket kInvalidSocket = -1;
#endif

namespace vietrace {

class TcpSocket {
public:
    TcpSocket() = default;
    explicit TcpSocket(NativeSocket fd) noexcept : fd_(fd) {}
    ~TcpSocket() noexcept;

    TcpSocket(const TcpSocket&) = delete;
    TcpSocket& operator=(const TcpSocket&) = delete;

    TcpSocket(TcpSocket&& other) noexcept;
    TcpSocket& operator=(TcpSocket&& other) noexcept;

    bool isValid() const noexcept { return fd_ != kInvalidSocket; }
    NativeSocket nativeHandle() const noexcept { return fd_; }
    void close() noexcept;

    void setTimeouts(int recvTimeoutMs, int sendTimeoutMs);

    static TcpSocket connectTo(const std::string& host, uint16_t port, int timeoutMs = 15000);
    static TcpSocket bindAndListen(const std::string& host, uint16_t port, int backlog = 64);
    TcpSocket acceptClient() const;

    void sendAll(const uint8_t* data, size_t len) const;
    void sendAll(const std::string& data) const;
    void recvExact(uint8_t* buffer, size_t len) const;
    int recvSome(uint8_t* buffer, size_t maxLen) const;

    // 4-byte big-endian length prefix + payload
    void sendFramed(const uint8_t* data, size_t len) const;
    std::vector<uint8_t> recvFramed(size_t maxPayloadBytes = 25 * 1024 * 1024) const;

private:
    NativeSocket fd_ = kInvalidSocket;
};

} // namespace vietrace
