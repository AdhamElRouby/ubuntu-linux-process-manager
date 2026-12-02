# Shortcuts around CMake:  make | make run | make clean
QT_PREFIX := $(shell brew --prefix qt 2>/dev/null)
CMAKE_FLAGS := $(if $(QT_PREFIX),-DCMAKE_PREFIX_PATH=$(QT_PREFIX),)

.PHONY: build run clean

build:
	cmake -S . -B build $(CMAKE_FLAGS)
	cmake --build build -j

run: build
	./build/Proctor

clean:
	rm -rf build
