#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace vietrace {

struct HttpRequest {
    std::string method;
    std::string rawTarget;
    std::string path;
    std::string version;
    std::unordered_map<std::string, std::string> queryParams;
    std::unordered_map<std::string, std::string> headers; // lowercase keys
    std::vector<uint8_t> body;

    std::string getHeader(const std::string& lowerKey) const {
        auto it = headers.find(lowerKey);
        return it == headers.end() ? "" : it->second;
    }

    std::string getQuery(const std::string& key, const std::string& defaultVal = "") const {
        auto it = queryParams.find(key);
        return it == queryParams.end() ? defaultVal : it->second;
    }

    std::string bodyAsString() const {
        return std::string(body.begin(), body.end());
    }
};

struct HttpResponse {
    int statusCode = 200;
    std::string statusText = "OK";
    std::unordered_map<std::string, std::string> headers;
    std::vector<uint8_t> body;

    static std::string defaultStatusText(int code) {
        switch (code) {
            case 200: return "OK";
            case 201: return "Created";
            case 204: return "No Content";
            case 400: return "Bad Request";
            case 404: return "Not Found";
            case 405: return "Method Not Allowed";
            case 409: return "Conflict";
            case 413: return "Payload Too Large";
            case 500: return "Internal Server Error";
            case 502: return "Bad Gateway";
            default: return "OK";
        }
    }

    static HttpResponse json(int code, const std::string& jsonBody) {
        HttpResponse resp;
        resp.statusCode = code;
        resp.statusText = defaultStatusText(code);
        resp.headers["Content-Type"] = "application/json; charset=utf-8";
        resp.body.assign(jsonBody.begin(), jsonBody.end());
        return resp;
    }

    static HttpResponse error(int code, const std::string& message) {
        std::string escaped;
        escaped.reserve(message.size() + 8);
        for (char c : message) {
            if (c == '"') escaped += "\\\"";
            else if (c == '\\') escaped += "\\\\";
            else if (c == '\n') escaped += "\\n";
            else if (c == '\r') continue;
            else escaped += c;
        }
        return json(code, "{\"error\":\"" + escaped + "\"}");
    }

    static HttpResponse bytes(int code, const std::string& contentType, std::vector<uint8_t> data) {
        HttpResponse resp;
        resp.statusCode = code;
        resp.statusText = defaultStatusText(code);
        resp.headers["Content-Type"] = contentType;
        resp.body = std::move(data);
        return resp;
    }

    static HttpResponse noContent() {
        HttpResponse resp;
        resp.statusCode = 204;
        resp.statusText = "No Content";
        return resp;
    }

    std::vector<uint8_t> serialize() const {
        std::string head = "HTTP/1.1 " + std::to_string(statusCode) + " " + statusText + "\r\n";
        head += "Access-Control-Allow-Origin: *\r\n";
        head += "Access-Control-Allow-Methods: GET, POST, DELETE, OPTIONS\r\n";
        head += "Access-Control-Allow-Headers: Content-Type\r\n";
        head += "Connection: close\r\n";
        head += "Content-Length: " + std::to_string(body.size()) + "\r\n";
        for (const auto& [k, v] : headers) {
            head += k + ": " + v + "\r\n";
        }
        head += "\r\n";

        std::vector<uint8_t> out;
        out.reserve(head.size() + body.size());
        out.insert(out.end(), head.begin(), head.end());
        out.insert(out.end(), body.begin(), body.end());
        return out;
    }
};

} // namespace vietrace
