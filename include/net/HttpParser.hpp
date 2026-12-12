#pragma once

#include "net/HttpTypes.hpp"
#include "net/TcpSocket.hpp"

#include <cstddef>

namespace vietrace {

class HttpParser {
public:
    static HttpRequest readRequest(const TcpSocket& client,
                                   size_t maxBodyBytes = 20 * 1024 * 1024);
};

} // namespace vietrace
