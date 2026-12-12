#include "net/HttpServer.hpp"

#include "net/HttpParser.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <thread>

namespace vietrace {

namespace {

std::string guessContentType(const std::filesystem::path& p) {
    std::string ext = p.extension().string();
    if (ext == ".html" || ext == ".htm") return "text/html; charset=utf-8";
    if (ext == ".css") return "text/css; charset=utf-8";
    if (ext == ".js") return "application/javascript; charset=utf-8";
    if (ext == ".json") return "application/json; charset=utf-8";
    if (ext == ".png") return "image/png";
    if (ext == ".jpg" || ext == ".jpeg") return "image/jpeg";
    if (ext == ".svg") return "image/svg+xml";
    if (ext == ".ico") return "image/x-icon";
    return "application/octet-stream";
}

} // namespace

HttpServer::HttpServer(std::string host, uint16_t port, std::string staticDir)
    : host_(std::move(host)), port_(port), staticDir_(std::move(staticDir)) {}

HttpServer::~HttpServer() {
    stop();
}

void HttpServer::setApiHandler(RequestHandler handler) {
    apiHandler_ = std::move(handler);
}

void HttpServer::start() {
    listener_ = TcpSocket::bindAndListen(host_, port_, 64);
    running_.store(true);
    std::cout << "[http_server] Listening on http://" << host_ << ":" << port_
              << " (static: " << staticDir_ << ")" << std::endl;

    while (running_.load()) {
        try {
            TcpSocket client = listener_.acceptClient();
            client.setTimeouts(30000, 30000);
            std::thread(&HttpServer::handleConnection, this, std::move(client)).detach();
        } catch (const std::exception& ex) {
            if (!running_.load()) break;
            std::cerr << "[http_server] accept error: " << ex.what() << std::endl;
        }
    }
}

void HttpServer::stop() {
    bool expected = true;
    if (running_.compare_exchange_strong(expected, false)) {
        listener_.close();
    }
}

void HttpServer::handleConnection(TcpSocket client) {
    HttpResponse resp;
    try {
        HttpRequest req = HttpParser::readRequest(client);
        if (req.method == "OPTIONS") {
            resp = HttpResponse::noContent();
        } else if (req.path.rfind("/api/", 0) == 0) {
            if (apiHandler_) {
                resp = apiHandler_(req);
            } else {
                resp = HttpResponse::error(404, "API handler not configured");
            }
        } else if (req.method == "GET") {
            resp = tryServeStatic(req.path);
        } else {
            resp = HttpResponse::error(405, "Method not allowed");
        }
    } catch (const std::exception& ex) {
        resp = HttpResponse::error(400, ex.what());
    }

    try {
        auto raw = resp.serialize();
        client.sendAll(raw.data(), raw.size());
    } catch (...) {
        // Client may have disconnected early
    }
}

HttpResponse HttpServer::tryServeStatic(const std::string& path) const {
    if (path.find("..") != std::string::npos) {
        return HttpResponse::error(400, "Invalid path");
    }

    std::string rel = (path == "/" || path.empty()) ? "index.html" : path.substr(1);
    std::filesystem::path base = std::filesystem::weakly_canonical(staticDir_);
    std::filesystem::path target = std::filesystem::weakly_canonical(base / rel);

    // Ensure target stays inside staticDir_
    auto baseStr = base.string();
    auto targetStr = target.string();
    if (targetStr.rfind(baseStr, 0) != 0 || !std::filesystem::is_regular_file(target)) {
        return HttpResponse::error(404, "File not found: " + path);
    }

    std::ifstream in(target, std::ios::binary);
    if (!in.is_open()) {
        return HttpResponse::error(500, "Failed to read file");
    }
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(in)),
                              std::istreambuf_iterator<char>());
    return HttpResponse::bytes(200, guessContentType(target), std::move(data));
}

} // namespace vietrace
