TEST_TARGET = radial-menu-tests

TEST_SOURCES = test_main.cpp test_click_filter.cpp test_ipc.cpp

COMPILE_FLAGS = -std=c++23 -Wall -Wextra -Wno-unused-parameter -I "../"
COMPILE_FLAGS += $(shell pkg-config --cflags gtest)
LINK_FLAGS = $(shell pkg-config --libs gtest) -pthread

all: $(TEST_TARGET)

$(TEST_TARGET): $(TEST_SOURCES) $(wildcard ../*.hpp)
	g++ $(COMPILE_FLAGS) $(TEST_SOURCES) $(LINK_FLAGS) -o $(TEST_TARGET)

test: $(TEST_TARGET)
	./$(TEST_TARGET)

clean:
	rm -f $(TEST_TARGET)

.PHONY: all test clean
