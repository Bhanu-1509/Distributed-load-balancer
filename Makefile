CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pthread -O2
TARGET = load_balancer
TEST_SERVER = test_server

SRCS = src/main.cpp src/LoadBalancer.cpp src/ServerPool.cpp src/HealthMonitor.cpp src/Logger.cpp
OBJS = $(SRCS:.cpp=.o)

TEST_SRCS = src/test_server.cpp
TEST_OBJS = $(TEST_SRCS:.cpp=.o)

all: $(TARGET) $(TEST_SERVER)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

$(TEST_SERVER): $(TEST_OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	rm -f $(OBJS) $(TEST_OBJS) $(TARGET) $(TEST_SERVER)
	rm -rf logs/*.log

.PHONY: all clean
