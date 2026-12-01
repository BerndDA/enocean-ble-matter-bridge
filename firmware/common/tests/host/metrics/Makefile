# Host unit tests for the Prometheus metrics writer (common/web/metrics.h; no Zephyr, no DK needed).
#   make        build and run
#   make clean

SRC_DIR  := ../../../web
CXXFLAGS := -std=c++17 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -I$(SRC_DIR)

BIN := build/test_metrics

.PHONY: test clean
test: $(BIN)
	./$(BIN)

$(BIN): test_metrics.cpp $(SRC_DIR)/metrics.h
	@mkdir -p build
	$(CXX) $(CXXFLAGS) -o $@ test_metrics.cpp

clean:
	rm -rf build
