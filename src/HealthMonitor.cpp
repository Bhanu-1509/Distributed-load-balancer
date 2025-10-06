#include "../include/HealthMonitor.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <cstring>

HealthMonitor::HealthMonitor(ServerPool& pool, int interval, int timeout)
    : server_pool(pool), running(false),
      check_interval_seconds(interval), timeout_seconds(timeout) {}

HealthMonitor::~HealthMonitor() {
    stop();
}

void HealthMonitor::start() {
    if (running.load()) {
        return;
    }

    running.store(true);
    monitor_thread = std::thread(&HealthMonitor::monitorLoop, this);
    Logger::getInstance().info("Health monitor started");
}

void HealthMonitor::stop() {
    if (!running.load()) {
        return;
    }

    running.store(false);
    if (monitor_thread.joinable()) {
        monitor_thread.join();
    }
    Logger::getInstance().info("Health monitor stopped");
}

void HealthMonitor::monitorLoop() {
    while (running.load()) {
        auto servers = server_pool.getAllServers();

        for (auto& server : servers) {
            bool is_healthy = checkServerHealth(server);
            ServerStatus old_status = server->status.load();
            ServerStatus new_status = is_healthy ? ServerStatus::HEALTHY : ServerStatus::UNHEALTHY;

            if (old_status != new_status) {
                server->status.store(new_status);
                std::string status_str = is_healthy ? "HEALTHY" : "UNHEALTHY";
                Logger::getInstance().warning(
                    "Server " + server->getAddress() + " status changed to " + status_str
                );
            }

            server->last_health_check = std::chrono::system_clock::now();
        }

        std::this_thread::sleep_for(std::chrono::seconds(check_interval_seconds));
    }
}

bool HealthMonitor::checkServerHealth(const std::shared_ptr<Server>& server) {
    return performHealthCheck(server->ip, server->port);
}

bool HealthMonitor::performHealthCheck(const std::string& ip, int port) {
    int sock = socket(AF_INET, SOCK_STREAM, 0);
    if (sock < 0) {
        return false;
    }

    fcntl(sock, F_SETFL, O_NONBLOCK);

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_port = htons(port);

    if (inet_pton(AF_INET, ip.c_str(), &server_addr.sin_addr) <= 0) {
        close(sock);
        return false;
    }

    connect(sock, (struct sockaddr*)&server_addr, sizeof(server_addr));

    struct pollfd pfd;
    pfd.fd = sock;
    pfd.events = POLLOUT;

    int poll_result = poll(&pfd, 1, timeout_seconds * 1000);

    bool is_healthy = false;
    if (poll_result > 0 && (pfd.revents & POLLOUT)) {
        int error = 0;
        socklen_t len = sizeof(error);
        if (getsockopt(sock, SOL_SOCKET, SO_ERROR, &error, &len) == 0 && error == 0) {
            is_healthy = true;
        }
    }

    close(sock);
    return is_healthy;
}
