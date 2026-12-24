# Desktop simulator + unit tests. `make`, `make test`, `make SAN=1 test`
CXXFLAGS := -std=gnu++11 -O2 -g -Wall -Wextra -Wno-unused-parameter -Wno-misleading-indentation -DFW_VERSION_STR='"$(shell cat ../VERSION)"'
B := build
ifdef SAN
CXXFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
B := build-san
endif
CORE := $(patsubst ../lib/core/src/%.cpp,$(B)/%.o,$(wildcard ../lib/core/src/*.cpp))
all: $(B)/sim
$(B)/%.o: ../lib/core/src/%.cpp $(wildcard ../lib/core/src/*.h) ; @mkdir -p $(B); $(CXX) $(CXXFLAGS) -c $< -o $@
$(B)/sim: main.cpp $(CORE) ; $(CXX) $(CXXFLAGS) $^ -o $@
$(B)/unit: ../test_e2e/unit.cpp $(CORE) ; $(CXX) $(CXXFLAGS) -I../lib/core/src $^ -o $@
test: $(B)/unit ; $(B)/unit
clean: ; rm -rf build build-san
.PHONY: all test clean
