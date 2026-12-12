#pragma once

#include <stdexcept>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#endif

namespace vietrace {

class WinsockGuard {
public:
    WinsockGuard() {
#ifdef _WIN32
        WSADATA wsaData{};
        int rc = WSAStartup(MAKEWORD(2, 2), &wsaData);
        if (rc != 0) {
            throw std::runtime_error("WSAStartup failed with error code: " + std::to_string(rc));
        }
#endif
    }

    ~WinsockGuard() {
#ifdef _WIN32
        WSACleanup();
#endif
    }

    WinsockGuard(const WinsockGuard&) = delete;
    WinsockGuard& operator=(const WinsockGuard&) = delete;
};

} // namespace vietrace
