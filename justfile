set windows-shell := ["powershell.exe", "-NoProfile", "-Command"]

default: release

release:
    cmake --preset release
    cmake --build --preset release --parallel

debug:
    cmake --preset debug
    cmake --build --preset debug --parallel

test: debug
    ctest --preset debug

docking:
    cmake --preset docking
    cmake --build --preset docking --parallel

test-docking: docking
    ctest --preset docking

demo:
    cmake --preset demo
    cmake --build --preset demo --parallel

run-demo *args: demo
    ./build/presets/demo/aurelia_example.exe {{args}}

qa: test

qa-all: test release
    ctest --preset release

clean:
    cmake -P cmake/CleanPresets.cmake

build: debug

smoke: debug
    ctest --preset debug -R "^aurelia_(smoke|widget_tests|controls_tests|window_controls_tests)$"

qa-gpu:
    cmake --preset demo -B build/presets/qa-gpu -DAURELIA_BUILD_TESTS=ON -DAURELIA_ENABLE_GPU_SMOKE=ON
    cmake --build build/presets/qa-gpu --parallel
    ctest --test-dir build/presets/qa-gpu --output-on-failure --no-tests=error

run *args: (run-demo args)
