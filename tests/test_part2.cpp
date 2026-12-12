#include "net/SocketOcrClient.hpp"
#include "net/TcpSocket.hpp"
#include "net/WinsockGuard.hpp"

#include <cmath>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace vietrace;

namespace {

int gTestsRun = 0;
int gTestsFailed = 0;

void expectTrue(bool cond, const std::string& name) {
    ++gTestsRun;
    if (!cond) {
        ++gTestsFailed;
        std::cerr << "[FAIL] " << name << "\n";
    } else {
        std::cout << "[PASS] " << name << "\n";
    }
}

void testTcpFramingLoopback() {
    // Bind on an ephemeral loopback port to test RAII TcpSocket + 4-byte framing
    const uint16_t port = 19091;
    TcpSocket listener = TcpSocket::bindAndListen("127.0.0.1", port);

    std::vector<uint8_t> receivedOnServer;
    std::string serverErr;
    std::thread serverThread([&]() {
        try {
            TcpSocket client = listener.acceptClient();
            receivedOnServer = client.recvFramed();
            std::string reply = "{\"ok\":true}";
            client.sendFramed(reinterpret_cast<const uint8_t*>(reply.data()), reply.size());
        } catch (const std::exception& ex) {
            serverErr = ex.what();
        }
    });

    try {
        // Send a 64 KB binary payload to verify multi-chunk TCP stream framing
        std::vector<uint8_t> payload(65536);
        for (size_t i = 0; i < payload.size(); ++i) {
            payload[i] = static_cast<uint8_t>((i * 31) & 0xFF);
        }

        TcpSocket client = TcpSocket::connectTo("127.0.0.1", port);
        client.sendFramed(payload.data(), payload.size());
        std::vector<uint8_t> replyBytes = client.recvFramed();
        serverThread.join();

        std::string reply(replyBytes.begin(), replyBytes.end());
        expectTrue(serverErr.empty(), "Loopback server had no error: " + serverErr);
        expectTrue(receivedOnServer == payload, "TcpSocket 4-byte framing preserves 64KB binary payload");
        expectTrue(reply == "{\"ok\":true}", "TcpSocket receives framed JSON reply");
    } catch (...) {
        listener.close();
        if (serverThread.joinable()) serverThread.join();
        throw;
    }
}

void testSocketOcrClientWithWorker(uint16_t workerPort) {
    SocketOcrClient ocr("127.0.0.1", workerPort, 10000);
    // 250 bytes => mock worker computes 2.0 + (250 % 500)/100.0 = 4.50 km
    std::vector<uint8_t> fakeImage(250, 0xAB);
    ExtractionResult res = ocr.extract(fakeImage);

    expectTrue(res.runDate.size() == 10 && res.runDate[4] == '-' && res.runDate[7] == '-',
               "SocketOcrClient receives valid YYYY-MM-DD date from Python worker");
    expectTrue(std::fabs(res.distanceKm - 4.50) < 1e-6,
               "SocketOcrClient receives expected mock distance (4.50 km)");
}

} // namespace

int main(int argc, char* argv[]) {
    try {
        WinsockGuard wsa;
        testTcpFramingLoopback();

        if (argc >= 2 && std::string(argv[1]) == "--with-worker") {
            uint16_t port = (argc >= 3) ? static_cast<uint16_t>(std::stoi(argv[2])) : 19001;
            testSocketOcrClientWithWorker(port);
        }
    } catch (const std::exception& ex) {
        std::cerr << "[ERROR] Uncaught exception: " << ex.what() << "\n";
        return 1;
    }

    std::cout << "\nPart 2 Summary: " << (gTestsRun - gTestsFailed) << "/" << gTestsRun
              << " tests passed.\n";
    return gTestsFailed == 0 ? 0 : 1;
}
