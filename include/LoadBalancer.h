#ifndef LOAD_BALANCER_H
#define LOAD_BALANCER_H

#include "ServerPool.h"
#include "HealthMonitor.h"
#include "Logger.h"
#include <thread>
#include <atomic>
#include <vector>

class LoadBalancer {
private:
    ServerPool server_pool;
    HealthMonitor health_monitor;
    int listen_port;
    int listen_socket;
    std::atomic<bool> running;
    std::vector<std::thread> worker_threads;
    std::atomic<long long> total_requests;

public:
    LoadBalancer(int port, LoadBalanceAlgorithm algo = LoadBalanceAlgorithm::ROUND_ROBIN);
    ~LoadBalancer();

    void addBackendServer(const std::string& ip, int port);
    bool start();
    void stop();
    void printStatus();

private:
    void acceptConnections();
    void handleClient(int client_socket, const std::string& client_ip);
    bool forwardRequest(int client_socket, std::shared_ptr<Server> backend_server);
    std::string getClientIP(int client_socket);
};

#endif
