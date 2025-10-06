#ifndef SERVER_POOL_H
#define SERVER_POOL_H

#include "Server.h"
#include <vector>
#include <memory>
#include <mutex>
#include <string>

enum class LoadBalanceAlgorithm {
    ROUND_ROBIN,
    LEAST_CONNECTIONS,
    IP_HASH
};

class ServerPool {
private:
    std::vector<std::shared_ptr<Server>> servers;
    mutable std::mutex pool_mutex;
    size_t round_robin_index;
    LoadBalanceAlgorithm algorithm;

public:
    ServerPool(LoadBalanceAlgorithm algo = LoadBalanceAlgorithm::ROUND_ROBIN);

    void addServer(const std::string& ip, int port);
    std::shared_ptr<Server> getNextServer(const std::string& client_ip = "");
    std::vector<std::shared_ptr<Server>> getAllServers() const;
    size_t getHealthyServerCount() const;
    void updateServerStatus(const std::string& address, ServerStatus status);

private:
    std::shared_ptr<Server> roundRobin();
    std::shared_ptr<Server> leastConnections();
    std::shared_ptr<Server> ipHash(const std::string& client_ip);
    size_t hashIP(const std::string& ip) const;
};

#endif
