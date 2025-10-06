#include "../include/LoadBalancer.h"
#include "../include/Logger.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <iomanip>
#include <csignal>
#include <vector>
#include <filesystem>

LoadBalancer* g_load_balancer = nullptr;

void signalHandler(int signum) {
    std::cout << "\nReceived interrupt signal. Shutting down..." << std::endl;
    if (g_load_balancer) {
        g_load_balancer->stop();
    }
    exit(signum);
}

struct Config {
    int listen_port = 8080;
    LoadBalanceAlgorithm algorithm = LoadBalanceAlgorithm::ROUND_ROBIN;
    std::vector<std::pair<std::string, int>> backend_servers;
};

Config loadConfig(const std::string& config_file) {
    Config config;
    std::ifstream file(config_file);

    if (!file.is_open()) {
        Logger::getInstance().warning("Config file not found, using defaults");
        return config;
    }

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') {
            continue;
        }

        size_t colon_pos = line.find(':');
        if (colon_pos != std::string::npos) {
            std::string ip = line.substr(0, colon_pos);
            int port = std::stoi(line.substr(colon_pos + 1));
            config.backend_servers.push_back({ip, port});
        }
    }

    file.close();
    return config;
}

void printUsage(const char* program_name) {
    std::cout << "Usage: " << program_name << " [options]\n"
              << "Options:\n"
              << "  -p PORT          Listen port (default: 8080)\n"
              << "  -a ALGORITHM     Load balancing algorithm:\n"
              << "                   rr  = Round Robin (default)\n"
              << "                   lc  = Least Connections\n"
              << "                   ip  = IP Hash\n"
              << "  -c CONFIG_FILE   Backend servers config file (default: config.txt)\n"
              << "  -h               Show this help\n"
              << std::endl;
}

int main(int argc, char* argv[]) {
    int listen_port = 8080;
    LoadBalanceAlgorithm algorithm = LoadBalanceAlgorithm::ROUND_ROBIN;
    std::string config_file = "config.txt";

    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "-p" && i + 1 < argc) {
            listen_port = std::stoi(argv[++i]);
        } else if (arg == "-a" && i + 1 < argc) {
            std::string algo = argv[++i];
            if (algo == "rr") {
                algorithm = LoadBalanceAlgorithm::ROUND_ROBIN;
            } else if (algo == "lc") {
                algorithm = LoadBalanceAlgorithm::LEAST_CONNECTIONS;
            } else if (algo == "ip") {
                algorithm = LoadBalanceAlgorithm::IP_HASH;
            } else {
                std::cerr << "Unknown algorithm: " << algo << std::endl;
                return 1;
            }
        } else if (arg == "-c" && i + 1 < argc) {
            config_file = argv[++i];
        } else if (arg == "-h") {
            printUsage(argv[0]);
            return 0;
        } else {
            std::cerr << "Unknown option: " << arg << std::endl;
            printUsage(argv[0]);
            return 1;
        }
    }

    // Ensure logs directory exists so the logger can open its log file
    try {
        std::filesystem::create_directories("logs");
    } catch (const std::exception& e) {
        std::cerr << "Warning: could not create logs directory: " << e.what() << std::endl;
    }

    Logger::initialize("logs/load_balancer.log", LogLevel::INFO);
    Logger::getInstance().info("Starting Load Balancer...");

    Config config = loadConfig(config_file);

    if (config.backend_servers.empty()) {
        Logger::getInstance().error("No backend servers configured!");
        std::cerr << "Error: No backend servers found in " << config_file << std::endl;
        std::cerr << "Please create a config file with backend servers (format: IP:PORT per line)" << std::endl;
        return 1;
    }

    LoadBalancer load_balancer(listen_port, algorithm);
    g_load_balancer = &load_balancer;

    std::signal(SIGINT, signalHandler);
    std::signal(SIGTERM, signalHandler);

    for (const auto& server : config.backend_servers) {
        load_balancer.addBackendServer(server.first, server.second);
    }

    std::string algo_name;
    switch (algorithm) {
        case LoadBalanceAlgorithm::ROUND_ROBIN:
            algo_name = "Round Robin";
            break;
        case LoadBalanceAlgorithm::LEAST_CONNECTIONS:
            algo_name = "Least Connections";
            break;
        case LoadBalanceAlgorithm::IP_HASH:
            algo_name = "IP Hash";
            break;
    }

    // Print a neatly formatted ASCII table summary
    const int field_width = 22;
    const int value_width = 28;
    auto line = [&]() {
        std::cout << "+" << std::string(field_width, '-') << "+" << std::string(value_width, '-') << "+\n";
    };

    line();
    std::cout << "|" << std::left << std::setw(field_width) << " Field" << "|" << std::left << std::setw(value_width) << " Value" << "|\n";
    line();
    std::cout << "|" << std::left << std::setw(field_width) << " Listen Port" << "|" << std::left << std::setw(value_width) << listen_port << "|\n";
    std::cout << "|" << std::left << std::setw(field_width) << " Algorithm" << "|" << std::left << std::setw(value_width) << algo_name << "|\n";
    std::cout << "|" << std::left << std::setw(field_width) << " Backend Servers" << "|" << std::left << std::setw(value_width) << std::to_string(config.backend_servers.size()) << "|\n";
    line();
    std::cout << "|" << std::left << std::setw(field_width) << " Backend Address" << "|" << std::left << std::setw(value_width) << "Port" << "|\n";
    line();
    for (const auto& server : config.backend_servers) {
        std::ostringstream addr;
        addr << server.first;
        std::cout << "|" << std::left << std::setw(field_width) << addr.str() << "|" << std::left << std::setw(value_width) << server.second << "|\n";
    }
    line();
    std::cout << std::endl;

    std::thread status_thread([&load_balancer]() {
        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(30));
            load_balancer.printStatus();
        }
    });
    status_thread.detach();

    if (!load_balancer.start()) {
        Logger::getInstance().error("Failed to start load balancer");
        return 1;
    }

    return 0;
}
