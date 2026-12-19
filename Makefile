CXX      ?= g++
CXXFLAGS := -std=c++17 -Wall -Wextra -Wpedantic -g -Iinclude

# Varsayılan: Üye 2'nin gerçek routing modülü.
# Broker Core'u tek başına denemek için stub: make ROUTING_SRC=tests/stubs/routing_stub.cpp
# (stub ile gerçek modül arasında geçerken önce "make clean" gerekir.)
ROUTING_SRC ?= src/routing.cpp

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
