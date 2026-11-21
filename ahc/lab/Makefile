CXX ?= g++
CXXFLAGS ?= -O3 -std=c++17 -DNDEBUG -Wall -Wextra -pedantic
HEADERS := $(wildcard include/*.hpp adapters/*.hpp)

.PHONY: all top100 test smoke clean
all: bin/ahc-solve
bin/ahc-solve: src/main.cpp $(HEADERS)
	mkdir -p bin
	$(CXX) $(CXXFLAGS) src/main.cpp -o $@
# Improved examples; these do not replace the original generic solver.
TOP100_BINARIES := bin/ahc028-top100 bin/ahc042-top100 bin/ahc051-top100
top100: $(TOP100_BINARIES)
bin/ahc%-top100: specialized/ahc%.cpp $(HEADERS)
	mkdir -p bin
	$(CXX) $(CXXFLAGS) $< -o $@

test: all
	python3 tests/test_engine.py
	python3 tests/classic_validation.py
	python3 tests/ahc004_order_validation.py
	python3 tests/ahc009_validation.py
	python3 tests/ahc041_check.py
	python3 tests/ahc073_check.py
	python3 tests/ahc074_check.py
	python3 tests/ahc028_check.py
	python3 tests/ahc042_check.py
	python3 tests/ahc051_check.py
smoke: all
	python3 scripts/benchmark.py --problems ahc001 ahc004 ahc006 ahc012 ahc073 --cases 2 --seconds 0.1 --workers 2 --out results/smoke
clean:
	rm -f bin/ahc-solve
