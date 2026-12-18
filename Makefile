CXX      ?= g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g -Iinclude

# Üye 2'nin modülü hazır olana kadar stub ile derlenir.
# Gerçek modül gelince: make ROUTING_SRC="src/protocol.cpp src/topic.cpp src/queue.cpp"
ROUTING_SRC ?= tests/stubs/routing_stub.cpp

SRC := src/main.cpp src/broker.cpp src/connection.cpp $(ROUTING_SRC)
OBJ := $(SRC:.cpp=.o)

broker: $(OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $(OBJ)

# Basit ama güvenli: herhangi bir başlık değişirse tüm nesneler yeniden derlenir.
$(OBJ): $(wildcard include/*.hpp)

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c -o $@ $<

clean:
	rm -f broker $(OBJ)

.PHONY: clean
