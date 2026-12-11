PLUGIN_NAME = radial-menu

SOURCE_FILES = main.cpp
HEADERS = click_filter.hpp ipc.hpp

COMPILE_FLAGS = -shared -fPIC --no-gnu-unique -g -std=c++23 -Wall -Wextra -Wno-unused-parameter -Wno-unused-value -Wno-missing-field-initializers -Wno-narrowing -Wno-pointer-arith
COMPILE_FLAGS += -I "/usr/include/pixman-1" -I "/usr/include/libdrm" -I "/usr/include" -I "$(HYPRLAND_HEADERS)" -I "$(HYPRLAND_HEADERS)/hyprland/protocols" -I "$(HYPRLAND_HEADERS)/hyprland/src"
COMPILE_FLAGS += $(shell pkg-config --cflags --libs lua5.5)

HYPRLAND_HEADERS ?= /usr/include/$(shell gcc -dumpmachine)

all: check_env $(PLUGIN_NAME).so

check_env:
	@if [ ! -d "$(HYPRLAND_HEADERS)" ]; then \
		echo "Error: HYPRLAND_HEADERS directory '$(HYPRLAND_HEADERS)' not found."; \
		echo "Please install hyprland-devel package or set HYPRLAND_HEADERS to your Hyprland source directory."; \
		exit 1; \
	fi

$(PLUGIN_NAME).so: $(SOURCE_FILES) $(HEADERS)
	g++ $(COMPILE_FLAGS) $(SOURCE_FILES) -o $(PLUGIN_NAME).so

clean:
	rm -f $(PLUGIN_NAME).so
	$(MAKE) -C tests clean

test:
	$(MAKE) -C tests test

.PHONY: all clean check_env test
