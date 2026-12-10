// local_server.hpp (tests) -- a listening socket on 127.0.0.1 that counts the connections it accepts and answers each one a plain
// HTTP 200: proves "no request" by a connection count (0), and the same request connecting when allowed (1).
#pragma once
#include <winsock2.h>
#include <ws2tcpip.h>
#include <atomic>
#include <string>
#include <thread>
#pragma comment(lib, "ws2_32.lib")

struct LocalServer {
    SOCKET ls = INVALID_SOCKET;
    int port = 0;
    std::atomic<int> accepted{0};
    std::atomic<bool> stop{false};
    std::thread th;
    std::string body = "hello";
    bool start(int want_port = 0) {   // 0: a free port
        WSADATA w;
        if (WSAStartup(MAKEWORD(2, 2), &w) != 0) return false;
        ls = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (ls == INVALID_SOCKET) return false;
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        a.sin_port = htons(static_cast<u_short>(want_port));
        if (bind(ls, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(ls, 8) != 0) return false;
        int len = sizeof a;
        getsockname(ls, reinterpret_cast<sockaddr*>(&a), &len);
        port = ntohs(a.sin_port);
        th = std::thread([this] {
            while (!stop.load()) {
                fd_set r;
                FD_ZERO(&r);
                FD_SET(ls, &r);
                timeval tv{ 0, 50000 };
                if (select(0, &r, nullptr, nullptr, &tv) <= 0) continue;
                SOCKET c = accept(ls, nullptr, nullptr);
                if (c == INVALID_SOCKET) continue;
                accepted.fetch_add(1);
                char buf[4096];
                recv(c, buf, sizeof buf, 0);   // the request's head (one read: enough for a small GET)
                const std::string ans = "HTTP/1.1 200 OK\r\nContent-Type: text/plain\r\nContent-Length: " + std::to_string(body.size()) +
                                        "\r\nConnection: close\r\n\r\n" + body;
                send(c, ans.data(), static_cast<int>(ans.size()), 0);
                shutdown(c, SD_SEND);
                closesocket(c);
            }
        });
        return true;
    }
    ~LocalServer() {
        stop = true;
        if (th.joinable()) th.join();
        if (ls != INVALID_SOCKET) closesocket(ls);
        WSACleanup();
    }
};
