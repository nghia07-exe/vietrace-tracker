CXX := g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -O2 -MMD -MP -Iinclude -Ithird_party
LDFLAGS := -lsqlite3 -lws2_32

BUILD_DIR := build
OBJ_DIR := $(BUILD_DIR)/obj

CORE_SRCS := \
	src/domain/Date.cpp \
	src/util/Sha256.cpp \
	src/core/BiWeeklyGoalRule.cpp \
	src/core/FlexibleCycleRule.cpp \
	src/storage/CsvRunRepository.cpp \
	src/storage/SqliteRunRepository.cpp \
	src/storage/ImageStore.cpp \
	src/core/TrackerService.cpp \
	src/gps/GpsTrackProcessor.cpp \
	src/gps/GpxCodec.cpp \
	src/storage/SqliteGpsRepository.cpp \
	src/gps/GpsService.cpp

NET_SRCS := \
	src/net/TcpSocket.cpp \
	src/net/SocketOcrClient.cpp

HTTP_SRCS := \
	src/net/HttpParser.cpp \
	src/net/HttpServer.cpp

CORE_OBJS := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(CORE_SRCS))
NET_OBJS := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(NET_SRCS))
HTTP_OBJS := $(patsubst src/%.cpp,$(OBJ_DIR)/%.o,$(HTTP_SRCS))
ALL_DEPS := $(CORE_OBJS:.o=.d) $(NET_OBJS:.o=.d) $(HTTP_OBJS:.o=.d) $(OBJ_DIR)/main_cli.d $(OBJ_DIR)/main_server.d

.PHONY: all cli server test-part1 test-part2 test-part3 test-gps clean

all: cli server

$(OBJ_DIR)/%.o: src/%.cpp
	@python -c "import os; os.makedirs(os.path.dirname('$@'), exist_ok=True)"
	$(CXX) $(CXXFLAGS) -c $< -o $@

cli: $(CORE_OBJS) $(NET_OBJS) $(OBJ_DIR)/main_cli.o
	$(CXX) $(CXXFLAGS) $^ -o $(BUILD_DIR)/vietrace_cli.exe $(LDFLAGS)

server: $(CORE_OBJS) $(NET_OBJS) $(HTTP_OBJS) $(OBJ_DIR)/main_server.o
	$(CXX) $(CXXFLAGS) $^ -o $(BUILD_DIR)/vietrace_server.exe $(LDFLAGS)

test-part1: $(CORE_OBJS) tests/test_part1.cpp
	@python -c "import os; os.makedirs('$(BUILD_DIR)', exist_ok=True)"
	$(CXX) $(CXXFLAGS) $(CORE_OBJS) tests/test_part1.cpp -o $(BUILD_DIR)/test_part1.exe $(LDFLAGS)
	./$(BUILD_DIR)/test_part1.exe

test-part2: $(NET_OBJS) tests/test_part2.cpp
	@python -c "import os; os.makedirs('$(BUILD_DIR)', exist_ok=True)"
	$(CXX) $(CXXFLAGS) $(NET_OBJS) tests/test_part2.cpp -o $(BUILD_DIR)/test_part2.exe $(LDFLAGS)

test-part3: $(CORE_OBJS) tests/test_part3.cpp
	@python -c "import os; os.makedirs('$(BUILD_DIR)', exist_ok=True)"
	$(CXX) $(CXXFLAGS) $(CORE_OBJS) tests/test_part3.cpp -o $(BUILD_DIR)/test_part3.exe $(LDFLAGS)
	./$(BUILD_DIR)/test_part3.exe

test-gps: $(CORE_OBJS) tests/test_gps.cpp
	@python -c "import os; os.makedirs('$(BUILD_DIR)', exist_ok=True)"
	$(CXX) $(CXXFLAGS) $(CORE_OBJS) tests/test_gps.cpp -o $(BUILD_DIR)/test_gps.exe $(LDFLAGS)
	./$(BUILD_DIR)/test_gps.exe

clean:
	@python -c "import shutil, os; shutil.rmtree('$(BUILD_DIR)', ignore_errors=True)"

-include $(ALL_DEPS)
