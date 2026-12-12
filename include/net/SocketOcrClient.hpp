#pragma once

#include "core/IImageExtractor.hpp"

#include <cstdint>
#include <string>

namespace vietrace {

class SocketOcrClient : public IImageExtractor {
public:
    SocketOcrClient(std::string host, uint16_t port, int timeoutMs = 30000);

    ExtractionResult extract(const std::vector<uint8_t>& imageBytes) override;

private:
    std::string host_;
    uint16_t port_;
    int timeoutMs_;
};

} // namespace vietrace
