# hotsmap - header-only library. This Makefile builds the tests and examples.
#
#   make test                    build + run the test-suite (multi-header)
#   make test-single             same tests against single_include/hotsmap.hpp
#   make examples                build + run the examples
#   make single                  regenerate single_include/hotsmap.hpp
#   make check-single            fail if single_include/hotsmap.hpp is stale, or clashes with include/
#   make matrix                  test with every STD below (needs g++ and/or clang++)
#   make sanitize                test with ASan + UBSan
#   make bench                   hotsmap vs std::unordered_map (needs C++11, takes ~1 min)
#   make all                     single + check + test + test-single + examples
#
# Variables:  CXX=clang++   STD=c++11   SAN=address,undefined   OPT=-O2

CXX		?= g++
STD		?= c++98
OPT		?= -O1
SAN		?=
PYTHON	?= python3

comma	:= ,
WARN	:= -Wall -Wextra -Werror -pedantic -Wshadow -Wconversion
CXXFLAGS_BASE := -std=$(STD) $(WARN) -g $(OPT) -MMD -MP
ifneq ($(SAN),)
CXXFLAGS_BASE += -fsanitize=$(SAN) -fno-sanitize-recover=all -fno-omit-frame-pointer
LDFLAGS_SAN := -fsanitize=$(SAN)
endif

TAG			:= $(STD)$(if $(SAN),-$(subst $(comma),+,$(SAN)))
BUILD		:= build/$(CXX)-$(TAG)
TEST_SRCS	:= $(wildcard tests/*.cpp)
EXAMPLES	:= $(basename $(notdir $(wildcard examples/*.cpp)))

.PHONY: all test test-single examples single check-single matrix sanitize bench clean

all: single check-single test test-single examples

# ---- tests (multi-header) ---------------------------------------------------

TEST_OBJS := $(patsubst tests/%.cpp,$(BUILD)/tests/%.o,$(TEST_SRCS))

$(BUILD)/tests/%.o: tests/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_BASE) -Iinclude -Itests -c $< -o $@

$(BUILD)/run_tests: $(TEST_OBJS)
	$(CXX) $(LDFLAGS_SAN) $^ -o $@

test: $(BUILD)/run_tests
	@echo "== $(CXX) -std=$(STD) $(SAN)"
	@$(BUILD)/run_tests | tail -n 3

# ---- tests (single header) --------------------------------------------------

SINGLE_BUILD := $(BUILD)-single
SINGLE_OBJS  := $(patsubst tests/%.cpp,$(SINGLE_BUILD)/tests/%.o,$(TEST_SRCS))

$(SINGLE_BUILD)/tests/%.o: tests/%.cpp single_include/hotsmap.hpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_BASE) -DHOTSMAP_TEST_SINGLE_HEADER -Isingle_include -Itests -c $< -o $@

$(SINGLE_BUILD)/run_tests: $(SINGLE_OBJS)
	$(CXX) $(LDFLAGS_SAN) $^ -o $@

test-single: $(SINGLE_BUILD)/run_tests
	@echo "== single header: $(CXX) -std=$(STD) $(SAN)"
	@$(SINGLE_BUILD)/run_tests | tail -n 3

# ---- examples ---------------------------------------------------------------

$(BUILD)/examples/%: examples/%.cpp $(wildcard include/hotsmap/*.hpp include/hotsmap/detail/*.hpp)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS_BASE) -Iinclude $< -o $@ $(LDFLAGS_SAN)

examples: $(addprefix $(BUILD)/examples/,$(EXAMPLES))
	@for e in $(EXAMPLES); do echo "== example: $$e"; $(BUILD)/examples/$$e > /dev/null || exit 1; done

# ---- single header ----------------------------------------------------------

single:
	$(PYTHON) scripts/amalgamate.py

single_include/hotsmap.hpp: $(wildcard include/hotsmap/*.hpp include/hotsmap/detail/*.hpp) scripts/amalgamate.py
	$(PYTHON) scripts/amalgamate.py

check-single:
	$(PYTHON) scripts/amalgamate.py --check
	@for f in tests/compile/*.cpp; do \
		$(CXX) -std=$(STD) $(WARN) -Iinclude -Isingle_include -fsyntax-only $$f || exit 1; \
	done; echo "both-headers check: ok"

# ---- convenience ------------------------------------------------------------

MATRIX_STDS := c++98 c++11 c++14 c++17 c++20

matrix:
	@for s in $(MATRIX_STDS); do \
		$(MAKE) --no-print-directory test test-single STD=$$s || exit 1; \
	done

sanitize:
	$(MAKE) --no-print-directory test test-single SAN=address,undefined

bench:
	@mkdir -p build
	$(CXX) -std=c++11 -O2 -Wall -Wextra -Iinclude benchmarks/bench.cpp -o build/bench
	./build/bench

clean:
	rm -rf build

-include $(shell find build -name '*.d' 2>/dev/null)
