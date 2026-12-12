#pragma once

#include "net/HttpTypes.hpp"
#include "net/TcpSocket.hpp"

#include <atomic>
#include <cstdint>
#include <functional>
#include <string>

namespace vietrace {

using RequestHandler = std::function<HttpResponse(const HttpRequest&)>;

class HttpServer {
public:
    HttpServer(std::string host, uint16_t port, std::string staticDir = "web");
    ~HttpServer();

    void setApiHandler(RequestHandler handler);

    // Blocking accept loop; call stop() from another thread or signal handler
    void start();
    void stop();

private:
    void handleConnection(TcpSocket client);
    HttpResponse tryServeStatic(const std::string& path) const;

    std::string host_;
    uint16_t port_;
    std::string staticDir_;
    RequestHandler apiHandler_;
    TcpSocket listener_;
    std::atomic<bool> running_{false};
};

} // namespace vietrace
