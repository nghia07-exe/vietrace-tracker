#include "net/SocketOcrClient.hpp"

#include "net/TcpSocket.hpp"

#include <nlohmann/json.hpp>
#include <stdexcept>

namespace vietrace {

SocketOcrClient::SocketOcrClient(std::string host, uint16_t port, int timeoutMs)
    : host_(std::move(host)), port_(port), timeoutMs_(timeoutMs) {}

ExtractionResult SocketOcrClient::extract(const std::vector<uint8_t>& imageBytes) {
    if (imageBytes.empty()) {
        throw std::invalid_argument("Cannot OCR empty image buffer");
    }

    TcpSocket sock = TcpSocket::connectTo(host_, port_, timeoutMs_);
    sock.sendFramed(imageBytes.data(), imageBytes.size());

    std::vector<uint8_t> respBytes = sock.recvFramed(1024 * 1024);
    std::string rawJson(respBytes.begin(), respBytes.end());

    nlohmann::json parsed;
    try {
        parsed = nlohmann::json::parse(rawJson);
    } catch (const std::exception& ex) {
        throw std::runtime_error("Invalid JSON from OCR worker: " + std::string(ex.what()));
    }

    if (parsed.contains("error") && !parsed["error"].is_null()) {
        throw std::runtime_error("OCR worker error: " + parsed["error"].get<std::string>());
    }

    if (!parsed.contains("date") || !parsed.contains("distance_km")) {
        throw std::runtime_error("OCR response missing required fields (date, distance_km): " + rawJson);
    }

    ExtractionResult result;
    result.runDate = parsed["date"].get<std::string>();
    result.distanceKm = parsed["distance_km"].get<double>();
    result.rawJson = std::move(rawJson);
    return result;
}

} // namespace vietrace
