#include "../include/ServerPool.h"
#include <algorithm>
#include <functional>

ServerPool::ServerPool(LoadBalanceAlgorithm algo)
    : round_robin_index(0), algorithm(algo) {}

void ServerPool::addServer(const std::string& ip, int port) {
    std::lock_guard<std::mutex> lock(pool_mutex);
    servers.push_back(std::make_shared<Server>(ip, port));
}

std::shared_ptr<Server> ServerPool::getNextServer(const std::string& client_ip) {
    std::lock_guard<std::mutex> lock(pool_mutex);

    if (servers.empty()) {
        return nullptr;
    }

    switch (algorithm) {
        case LoadBalanceAlgorithm::ROUND_ROBIN:
            return roundRobin();
        case LoadBalanceAlgorithm::LEAST_CONNECTIONS:
            return leastConnections();
        case LoadBalanceAlgorithm::IP_HASH:
            return ipHash(client_ip);
        default:
            return roundRobin();
    }
}

std::shared_ptr<Server> ServerPool::roundRobin() {
    size_t attempts = 0;

    while (attempts < servers.size()) {
        auto& server = servers[round_robin_index];
        round_robin_index = (round_robin_index + 1) % servers.size();

        if (server->status.load() == ServerStatus::HEALTHY) {
            return server;
        }
        attempts++;
    }

    return nullptr;
}

std::shared_ptr<Server> ServerPool::leastConnections() {
    std::shared_ptr<Server> best_server = nullptr;
    int min_connections = INT32_MAX;

    for (auto& server : servers) {
        if (server->status.load() == ServerStatus::HEALTHY) {
            int conns = server->active_connections.load();
            if (conns < min_connections) {
                min_connections = conns;
                best_server = server;
            }
        }
    }

    return best_server;
}

std::shared_ptr<Server> ServerPool::ipHash(const std::string& client_ip) {
    if (servers.empty()) {
        return nullptr;
    }

    std::vector<std::shared_ptr<Server>> healthy_servers;
    for (auto& server : servers) {
        if (server->status.load() == ServerStatus::HEALTHY) {
            healthy_servers.push_back(server);
        }
    }

    if (healthy_servers.empty()) {
        return nullptr;
    }

    size_t hash = hashIP(client_ip);
    size_t index = hash % healthy_servers.size();
    return healthy_servers[index];
}

size_t ServerPool::hashIP(const std::string& ip) const {
    return std::hash<std::string>{}(ip);
}

std::vector<std::shared_ptr<Server>> ServerPool::getAllServers() const {
    std::lock_guard<std::mutex> lock(pool_mutex);
    return servers;
}

size_t ServerPool::getHealthyServerCount() const {
    std::lock_guard<std::mutex> lock(pool_mutex);
    size_t count = 0;
    for (const auto& server : servers) {
        if (server->status.load() == ServerStatus::HEALTHY) {
            count++;
        }
    }
    return count;
}

void ServerPool::updateServerStatus(const std::string& address, ServerStatus status) {
    std::lock_guard<std::mutex> lock(pool_mutex);
    for (auto& server : servers) {
        if (server->getAddress() == address) {
            server->status.store(status);
            break;
        }
    }
}
