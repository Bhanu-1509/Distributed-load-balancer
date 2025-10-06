#include "../include/Logger.h"
#include <chrono>
#include <iomanip>
#include <sstream>
#include <iostream>

std::unique_ptr<Logger> Logger::instance = nullptr;
std::mutex Logger::instance_mutex;

Logger::Logger(const std::string& filename, LogLevel level)
    : min_level(level) {
    log_file.open(filename, std::ios::app);
    if (!log_file.is_open()) {
        std::cerr << "Failed to open log file: " << filename << std::endl;
    }
}

Logger::~Logger() {
    if (log_file.is_open()) {
        log_file.close();
    }
}

Logger& Logger::getInstance() {
    std::lock_guard<std::mutex> lock(instance_mutex);
    if (!instance) {
        instance.reset(new Logger("logs/load_balancer.log"));
    }
    return *instance;
}

void Logger::initialize(const std::string& filename, LogLevel level) {
    std::lock_guard<std::mutex> lock(instance_mutex);
    instance.reset(new Logger(filename, level));
}

void Logger::log(LogLevel level, const std::string& message) {
    if (level < min_level) {
        return;
    }

    std::lock_guard<std::mutex> lock(log_mutex);
    std::string log_entry = "[" + getCurrentTimestamp() + "] " +
                           "[" + levelToString(level) + "] " +
                           message;

    if (log_file.is_open()) {
        log_file << log_entry << std::endl;
        log_file.flush();
    }

    std::cout << log_entry << std::endl;
}

void Logger::info(const std::string& message) {
    log(LogLevel::INFO, message);
}

void Logger::warning(const std::string& message) {
    log(LogLevel::WARNING, message);
}

void Logger::error(const std::string& message) {
    log(LogLevel::ERROR, message);
}

void Logger::debug(const std::string& message) {
    log(LogLevel::DEBUG, message);
}

std::string Logger::getCurrentTimestamp() {
    auto now = std::chrono::system_clock::now();
    auto time = std::chrono::system_clock::to_time_t(now);
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;

    std::stringstream ss;
    ss << std::put_time(std::localtime(&time), "%Y-%m-%d %H:%M:%S");
    ss << '.' << std::setfill('0') << std::setw(3) << ms.count();
    return ss.str();
}

std::string Logger::levelToString(LogLevel level) {
    switch (level) {
        case LogLevel::INFO:    return "INFO";
        case LogLevel::WARNING: return "WARN";
        case LogLevel::ERROR:   return "ERROR";
        case LogLevel::DEBUG:   return "DEBUG";
        default:                return "UNKNOWN";
    }
}
