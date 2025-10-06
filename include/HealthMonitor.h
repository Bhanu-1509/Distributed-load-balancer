#ifndef HEALTH_MONITOR_H
#define HEALTH_MONITOR_H

#include "ServerPool.h"
#include "Logger.h"
#include <thread>
#include <atomic>
#include <chrono>

class HealthMonitor {
private:
    ServerPool& server_pool;
    std::thread monitor_thread;
    std::atomic<bool> running;
    int check_interval_seconds;
    int timeout_seconds;

public:
    HealthMonitor(ServerPool& pool, int interval = 5, int timeout = 2);
    ~HealthMonitor();

    void start();
    void stop();

private:
    void monitorLoop();
    bool checkServerHealth(const std::shared_ptr<Server>& server);
    bool performHealthCheck(const std::string& ip, int port);
};

#endif
