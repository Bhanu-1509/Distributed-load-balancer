#include "../include/LoadBalancer.h"
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <cstring>
#include <errno.h>
#include <poll.h>
#include <sstream>
#include <iomanip>
#include <iostream>

LoadBalancer::LoadBalancer(int port, LoadBalanceAlgorithm algo)
    : server_pool(algo), health_monitor(server_pool),
      listen_port(port), listen_socket(-1), running(false), total_requests(0) {}

LoadBalancer::~LoadBalancer() {
    stop();
}

void LoadBalancer::addBackendServer(const std::string& ip, int port) {
    server_pool.addServer(ip, port);
    Logger::getInstance().info("Added backend server: " + ip + ":" + std::to_string(port));
}

bool LoadBalancer::start() {
    listen_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (listen_socket < 0) {
        Logger::getInstance().error("Failed to create socket");
        return false;
    }

    int opt = 1;
    if (setsockopt(listen_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) < 0) {
        Logger::getInstance().error("Failed to set socket options");
        close(listen_socket);
        return false;
    }

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(listen_port);

    if (bind(listen_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        Logger::getInstance().error("Failed to bind to port " + std::to_string(listen_port));
        close(listen_socket);
        return false;
    }

    if (listen(listen_socket, 128) < 0) {
        Logger::getInstance().error("Failed to listen on socket");
        close(listen_socket);
        return false;
    }

    running.store(true);
    health_monitor.start();

    Logger::getInstance().info("Load balancer started on port " + std::to_string(listen_port));

    acceptConnections();

    return true;
}

void LoadBalancer::stop() {
    if (!running.load()) {
        return;
    }

    running.store(false);
    health_monitor.stop();

    if (listen_socket >= 0) {
        close(listen_socket);
        listen_socket = -1;
    }

    for (auto& thread : worker_threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }
    worker_threads.clear();

    Logger::getInstance().info("Load balancer stopped");
}

void LoadBalancer::acceptConnections() {
    while (running.load()) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        int client_socket = accept(listen_socket, (struct sockaddr*)&client_addr, &client_len);

        if (client_socket < 0) {
            if (errno == EINTR || !running.load()) {
                break;
            }
            Logger::getInstance().error("Failed to accept connection");
            continue;
        }

        char client_ip[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);

        total_requests.fetch_add(1);

        std::thread worker(&LoadBalancer::handleClient, this, client_socket, std::string(client_ip));
        worker.detach();
    }
}

void LoadBalancer::handleClient(int client_socket, const std::string& client_ip) {
    auto backend_server = server_pool.getNextServer(client_ip);

    if (!backend_server) {
        Logger::getInstance().warning("No healthy backend servers available for client " + client_ip);
        const char* error_msg = "HTTP/1.1 503 Service Unavailable\r\n\r\nNo backend servers available\n";
        send(client_socket, error_msg, strlen(error_msg), 0);
        close(client_socket);
        return;
    }

    Logger::getInstance().info("Routing request from " + client_ip + " to " + backend_server->getAddress());

    backend_server->active_connections.fetch_add(1);
    backend_server->total_requests.fetch_add(1);

    bool success = forwardRequest(client_socket, backend_server);

    backend_server->active_connections.fetch_sub(1);

    if (!success) {
        Logger::getInstance().error("Failed to forward request to " + backend_server->getAddress());
    }

    close(client_socket);
}

bool LoadBalancer::forwardRequest(int client_socket, std::shared_ptr<Server> backend_server) {
    int backend_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (backend_socket < 0) {
        return false;
    }

    struct sockaddr_in backend_addr;
    memset(&backend_addr, 0, sizeof(backend_addr));
    backend_addr.sin_family = AF_INET;
    backend_addr.sin_port = htons(backend_server->port);

    if (inet_pton(AF_INET, backend_server->ip.c_str(), &backend_addr.sin_addr) <= 0) {
        close(backend_socket);
        return false;
    }

    if (connect(backend_socket, (struct sockaddr*)&backend_addr, sizeof(backend_addr)) < 0) {
        close(backend_socket);
        return false;
    }

    char buffer[4096];
    struct pollfd fds[2];
    fds[0].fd = client_socket;
    fds[0].events = POLLIN;
    fds[1].fd = backend_socket;
    fds[1].events = POLLIN;

    bool client_closed = false;
    bool backend_closed = false;

    while (!client_closed && !backend_closed) {
        int poll_result = poll(fds, 2, 5000);

        if (poll_result <= 0) {
            break;
        }

        if (fds[0].revents & POLLIN) {
            ssize_t bytes = recv(client_socket, buffer, sizeof(buffer), 0);
            if (bytes <= 0) {
                client_closed = true;
            } else {
                send(backend_socket, buffer, bytes, 0);
            }
        }

        if (fds[1].revents & POLLIN) {
            ssize_t bytes = recv(backend_socket, buffer, sizeof(buffer), 0);
            if (bytes <= 0) {
                backend_closed = true;
            } else {
                send(client_socket, buffer, bytes, 0);
            }
        }
    }

    close(backend_socket);
    return true;
}

std::string LoadBalancer::getClientIP(int client_socket) {
    struct sockaddr_in addr;
    socklen_t addr_len = sizeof(addr);
    getpeername(client_socket, (struct sockaddr*)&addr, &addr_len);

    char ip[INET_ADDRSTRLEN];
    inet_ntop(AF_INET, &addr.sin_addr, ip, INET_ADDRSTRLEN);
    return std::string(ip);
}

void LoadBalancer::printStatus() {
    auto servers = server_pool.getAllServers();

    // Pretty ASCII table via logger
    std::ostringstream out;
    const int addr_w = 22;
    const int status_w = 12;
    const int num_w = 8;
    auto line = [&]() {
        out << "+" << std::string(addr_w, '-') << "+" << std::string(status_w, '-') << "+" << std::string(num_w, '-') << "+" << std::string(num_w, '-') << "+\n";
    };

    line();
    out << "|" << std::left << std::setw(addr_w) << " Address" << "|" << std::left << std::setw(status_w) << " Status" << "|" << std::left << std::setw(num_w) << " Active" << "|" << std::left << std::setw(num_w) << " Total" << "|\n";
    line();
    out << "|" << std::left << std::setw(addr_w) << "Total Requests" << "|" << std::left << std::setw(status_w) << "" << "|" << std::left << std::setw(num_w) << "" << "|" << std::left << std::setw(num_w) << total_requests.load() << "|\n";
    line();

    for (const auto& server : servers) {
        std::string status_str = (server->status.load() == ServerStatus::HEALTHY) ? "HEALTHY" : "UNHEALTHY";
        out << "|" << std::left << std::setw(addr_w) << server->getAddress()
            << "|" << std::left << std::setw(status_w) << status_str
            << "|" << std::left << std::setw(num_w) << server->active_connections.load()
            << "|" << std::left << std::setw(num_w) << server->total_requests.load()
            << "|\n";
    }
    line();

    // Log (timestamped) and also print raw table to stdout for a clean console view
    Logger::getInstance().info(out.str());
    std::cout << out.str() << std::endl;
}
