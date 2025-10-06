#include <iostream>
#include <thread>
#include <vector>
#include <chrono>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#include <cstring>
#include <csignal>

int g_server_socket = -1;

void signalHandler(int signum) {
    std::cout << "\nShutting down test server..." << std::endl;
    if (g_server_socket >= 0) {
        close(g_server_socket);
    }
    exit(signum);
}

void runTestServer(int port) {
    int server_socket = socket(AF_INET, SOCK_STREAM, 0);
    if (server_socket < 0) {
        std::cerr << "Failed to create socket" << std::endl;
        return;
    }

    g_server_socket = server_socket;

    int opt = 1;
    setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

    struct sockaddr_in server_addr;
    memset(&server_addr, 0, sizeof(server_addr));
    server_addr.sin_family = AF_INET;
    server_addr.sin_addr.s_addr = INADDR_ANY;
    server_addr.sin_port = htons(port);

    if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
        std::cerr << "Failed to bind to port " << port << std::endl;
        close(server_socket);
        return;
    }

    if (listen(server_socket, 10) < 0) {
        std::cerr << "Failed to listen" << std::endl;
        close(server_socket);
        return;
    }

    std::cout << "Test server listening on port " << port << std::endl;

    int request_count = 0;

    while (true) {
        struct sockaddr_in client_addr;
        socklen_t client_len = sizeof(client_addr);

        int client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_len);
        if (client_socket < 0) {
            break;
        }

        request_count++;

        char buffer[4096];
        ssize_t bytes_read = recv(client_socket, buffer, sizeof(buffer) - 1, 0);

        if (bytes_read > 0) {
            buffer[bytes_read] = '\0';

            std::string response = "HTTP/1.1 200 OK\r\n"
                                 "Content-Type: text/plain\r\n"
                                 "Connection: close\r\n"
                                 "\r\n"
                                 "Hello from backend server on port " + std::to_string(port) + "\n" +
                                 "Request #" + std::to_string(request_count) + "\n";

            send(client_socket, response.c_str(), response.length(), 0);

            std::cout << "[Port " << port << "] Request #" << request_count << " handled" << std::endl;
        }

        close(client_socket);
    }

    close(server_socket);
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        std::cerr << "Usage: " << argv[0] << " <port1> [port2] [port3] ..." << std::endl;
        std::cerr << "Example: " << argv[0] << " 8081 8082 8083 8084" << std::endl;
        return 1;
    }

    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    std::vector<std::thread> threads;

    std::cout << "Starting " << (argc - 1) << " test backend servers..." << std::endl;

    for (int i = 1; i < argc; i++) {
        int port = std::stoi(argv[i]);
        threads.emplace_back(runTestServer, port);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }

    for (auto& thread : threads) {
        if (thread.joinable()) {
            thread.join();
        }
    }

    return 0;
}
