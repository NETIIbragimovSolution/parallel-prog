CXX      = mpicxx
CXXFLAGS = -O2 -std=c++17

all: integration_mpi matvec_mpi

integration_mpi: integration_mpi.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

matvec_mpi: matvec_mpi.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

clean:
	rm -f integration_mpi matvec_mpi

.PHONY: all clean
