#include "net/HttpParser.hpp"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <sstream>
#include <stdexcept>

namespace vietrace {

namespace {

std::string trim(const std::string& s) {
    size_t start = 0;
    while (start < s.size() && (s[start] == ' ' || s[start] == '\t' || s[start] == '\r')) {
        ++start;
    }
    size_t end = s.size();
    while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t' || s[end - 1] == '\r')) {
        --end;
    }
    return s.substr(start, end - start);
}

std::string toLower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string urlDecode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '+') {
            out.push_back(' ');
        } else if (s[i] == '%' && i + 2 < s.size()) {
            auto hexVal = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int hi = hexVal(s[i + 1]);
            int lo = hexVal(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
            } else {
                out.push_back(s[i]);
            }
        } else {
            out.push_back(s[i]);
        }
    }
    return out;
}

void parseTarget(const std::string& rawTarget,
                 std::string& outPath,
                 std::unordered_map<std::string, std::string>& outQuery) {
    auto qPos = rawTarget.find('?');
    if (qPos == std::string::npos) {
        outPath = rawTarget;
        return;
    }
    outPath = rawTarget.substr(0, qPos);
    std::string query = rawTarget.substr(qPos + 1);
    std::istringstream iss(query);
    std::string pair;
    while (std::getline(iss, pair, '&')) {
        if (pair.empty()) continue;
        auto eq = pair.find('=');
        if (eq == std::string::npos) {
            outQuery[urlDecode(pair)] = "";
        } else {
            outQuery[urlDecode(pair.substr(0, eq))] = urlDecode(pair.substr(eq + 1));
        }
    }
}

size_t findHeaderTerminator(const std::vector<uint8_t>& buf) {
    if (buf.size() < 4) return std::string::npos;
    for (size_t i = 0; i + 3 < buf.size(); ++i) {
        if (buf[i] == '\r' && buf[i + 1] == '\n' && buf[i + 2] == '\r' && buf[i + 3] == '\n') {
            return i;
        }
    }
    return std::string::npos;
}

} // namespace

HttpRequest HttpParser::readRequest(const TcpSocket& client, size_t maxBodyBytes) {
    constexpr size_t kMaxHeaderBytes = 64 * 1024;
    std::vector<uint8_t> buffer;
    buffer.reserve(4096);

    uint8_t chunk[4096];
    size_t headerEnd = std::string::npos;

    while (headerEnd == std::string::npos) {
        int n = client.recvSome(chunk, sizeof(chunk));
        if (n <= 0) {
            throw std::runtime_error("Client closed connection before completing HTTP headers");
        }
        buffer.insert(buffer.end(), chunk, chunk + n);
        headerEnd = findHeaderTerminator(buffer);
        if (headerEnd == std::string::npos && buffer.size() > kMaxHeaderBytes) {
            throw std::runtime_error("HTTP headers exceed maximum size");
        }
    }

    std::string headerBlock(buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(headerEnd));
    std::istringstream stream(headerBlock);
    std::string requestLine;
    if (!std::getline(stream, requestLine)) {
        throw std::runtime_error("Empty HTTP request line");
    }
    requestLine = trim(requestLine);

    HttpRequest req;
    {
        std::istringstream rl(requestLine);
        if (!(rl >> req.method >> req.rawTarget >> req.version)) {
            throw std::runtime_error("Malformed HTTP request line: " + requestLine);
        }
    }
    parseTarget(req.rawTarget, req.path, req.queryParams);

    std::string line;
    while (std::getline(stream, line)) {
        line = trim(line);
        if (line.empty()) continue;
        auto colon = line.find(':');
        if (colon == std::string::npos) continue;
        std::string key = toLower(trim(line.substr(0, colon)));
        std::string val = trim(line.substr(colon + 1));
        req.headers[key] = val;
    }

    size_t contentLength = 0;
    std::string clHeader = req.getHeader("content-length");
    if (!clHeader.empty()) {
        try {
            contentLength = static_cast<size_t>(std::stoull(clHeader));
        } catch (...) {
            throw std::runtime_error("Invalid Content-Length header: " + clHeader);
        }
    }

    if (contentLength > maxBodyBytes) {
        throw std::runtime_error("Payload exceeds maximum allowed size");
    }

    size_t bodyStart = headerEnd + 4;
    if (contentLength > 0) {
        req.body.reserve(contentLength);
        if (buffer.size() > bodyStart) {
            size_t alreadyHave = std::min(contentLength, buffer.size() - bodyStart);
            req.body.insert(req.body.end(),
                            buffer.begin() + static_cast<std::ptrdiff_t>(bodyStart),
                            buffer.begin() + static_cast<std::ptrdiff_t>(bodyStart + alreadyHave));
        }
        while (req.body.size() < contentLength) {
            size_t remaining = contentLength - req.body.size();
            size_t toRead = std::min(remaining, sizeof(chunk));
            int n = client.recvSome(chunk, toRead);
            if (n <= 0) {
                throw std::runtime_error("Client disconnected before sending complete HTTP body");
            }
            req.body.insert(req.body.end(), chunk, chunk + n);
        }
    }

    return req;
}

} // namespace vietrace
