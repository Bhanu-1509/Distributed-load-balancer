#ifndef LOGGER_H
#define LOGGER_H

#include <string>
#include <fstream>
#include <mutex>
#include <memory>

enum class LogLevel {
    INFO,
    WARNING,
    ERROR,
    DEBUG
};

class Logger {
private:
    static std::unique_ptr<Logger> instance;
    static std::mutex instance_mutex;

    std::ofstream log_file;
    std::mutex log_mutex;
    LogLevel min_level;

    Logger(const std::string& filename, LogLevel level = LogLevel::INFO);

public:
    static Logger& getInstance();
    static void initialize(const std::string& filename, LogLevel level = LogLevel::INFO);

    void log(LogLevel level, const std::string& message);
    void info(const std::string& message);
    void warning(const std::string& message);
    void error(const std::string& message);
    void debug(const std::string& message);

    ~Logger();

private:
    std::string getCurrentTimestamp();
    std::string levelToString(LogLevel level);
};

#endif
