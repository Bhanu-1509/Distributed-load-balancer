#ifndef SERVER_H
#define SERVER_H

#include <string>
#include <atomic>
#include <chrono>

enum class ServerStatus {
    HEALTHY,
    UNHEALTHY,
    UNKNOWN
};

struct Server {
    std::string ip;
    int port;
    std::atomic<ServerStatus> status;
    std::atomic<int> active_connections;
    std::atomic<long long> total_requests;
    std::chrono::system_clock::time_point last_health_check;

    Server(const std::string& ip, int port)
        : ip(ip), port(port), status(ServerStatus::UNKNOWN),
          active_connections(0), total_requests(0),
          last_health_check(std::chrono::system_clock::now()) {}

    std::string getAddress() const {
        return ip + ":" + std::to_string(port);
    }
};

#endif
