CXX ?= c++
CXXFLAGS ?= -O2 -std=c++17 -Wall -Wextra -pedantic

.PHONY: all test clean
all: build/nave

build/nave: src/main.cpp
	mkdir -p build
	$(CXX) $(CXXFLAGS) $< -o $@

test: build/nave
	sh tests/native.sh

clean:
	rm -rf build
