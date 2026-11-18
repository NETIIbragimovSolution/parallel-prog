# macOS (Apple clang + brew libomp):  make
# Linux (g++):                         make OMPFLAGS=-fopenmp
OMP      ?= /opt/homebrew/opt/libomp
OMPFLAGS ?= -Xpreprocessor -fopenmp -I$(OMP)/include -L$(OMP)/lib -lomp
CXX      ?= clang++
CXXFLAGS ?= -O2 -std=c++17

all: integration_omp prime_omp

integration_omp: integration_omp.cpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(OMPFLAGS)

prime_omp: prime_omp.cpp
	$(CXX) $(CXXFLAGS) $< -o $@ $(OMPFLAGS)

clean:
	rm -f integration_omp prime_omp

.PHONY: all clean
