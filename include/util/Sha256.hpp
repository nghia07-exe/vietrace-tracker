#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vietrace {

class Sha256 {
public:
    static std::string hashBytes(const uint8_t* data, size_t len);
    static std::string hashBytes(const std::vector<uint8_t>& data);
    static std::string hashString(const std::string& text);
};

} // namespace vietrace
