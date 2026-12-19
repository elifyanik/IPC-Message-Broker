CXX      ?= g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g -Iinclude

.RECIPEPREFIX := >
.DEFAULT_GOAL := all

# Broker and routing engine
ROUTING_SRC := src/routing.cpp

SRC := src/main.cpp src/broker.cpp src/connection.cpp $(ROUTING_SRC)
OBJ := $(SRC:.cpp=.o)

# Client SDK and applications
CLIENT_OBJ := src/client.o
PUBLISHER_OBJ := src/publisher.o $(CLIENT_OBJ)
SUBSCRIBER_OBJ := src/subscriber.o $(CLIENT_OBJ)
TEST_OBJ := tests/client_smoke_test.o $(CLIENT_OBJ)

ALL_OBJ := $(sort $(OBJ) $(PUBLISHER_OBJ) $(SUBSCRIBER_OBJ) $(TEST_OBJ))

all: broker publisher subscriber

broker: $(OBJ)
>$(CXX) $(CXXFLAGS) -o $@ $^

publisher: $(PUBLISHER_OBJ)
>$(CXX) $(CXXFLAGS) -o $@ $^

subscriber: $(SUBSCRIBER_OBJ)
>$(CXX) $(CXXFLAGS) -o $@ $^

client_smoke_test: $(TEST_OBJ)
>$(CXX) $(CXXFLAGS) -o $@ $^

# Rebuild objects when headers change
$(ALL_OBJ): $(wildcard include/*.hpp)

%.o: %.cpp
>$(CXX) $(CXXFLAGS) -c -o $@ $<

# Run all automated test suites
test: broker publisher subscriber client_smoke_test
>bash tests/run_tests.sh
>timeout 180s python3 -u tests/core_tests.py ./broker

clean:
>rm -f broker publisher subscriber client_smoke_test $(ALL_OBJ)

.PHONY: all test clean
