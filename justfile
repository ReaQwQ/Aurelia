set windows-shell := ["powershell.exe", "-NoProfile", "-Command"]

config := env("AURELIA_CONFIG", "Debug")
build_dir := env("AURELIA_BUILD_DIR", "build/" + lowercase(config))
imgui_dir := env("AURELIA_IMGUI_DIR", "")

default:
    @just --list

# Configure with tests enabled; fetch pinned ImGui if not supplied or vendored.
configure:
    cmake -S . -B "{{build_dir}}" -DCMAKE_BUILD_TYPE="{{config}}" -DAURELIA_BUILD_TESTS=ON -DAURELIA_IMGUI_DIR="{{imgui_dir}}" -DAURELIA_ENABLE_GPU_SMOKE=OFF

build: configure
    cmake --build "{{build_dir}}" --config "{{config}}" --parallel

# Focused unit tests.
test: build
    ctest --test-dir "{{build_dir}}" -C "{{config}}" --output-on-failure -E "^aurelia_(smoke|gpu_smoke)$"

# Headless ImGui smoke (no native window/GPU required).
smoke: build
    ctest --test-dir "{{build_dir}}" -C "{{config}}" --output-on-failure -R "^aurelia_(smoke|widget_tests|controls_tests|window_controls_tests)$"

# Run the full CTest suite.
qa: build
    ctest --test-dir "{{build_dir}}" -C "{{config}}" --output-on-failure --no-tests=error

qa-all:
    just --set config Debug --set build_dir build/debug qa
    just --set config Release --set build_dir build/release qa

# Opt-in Windows D3D11 initialization/render/present smoke; needs Windows + GPU.
qa-gpu:
    cmake -S . -B "{{build_dir}}" -DCMAKE_BUILD_TYPE="{{config}}" -DAURELIA_BUILD_TESTS=ON -DAURELIA_BUILD_EXAMPLE=ON -DAURELIA_ENABLE_GPU_SMOKE=ON -DAURELIA_IMGUI_DIR="{{imgui_dir}}"
    cmake --build "{{build_dir}}" --config "{{config}}" --parallel
    ctest --test-dir "{{build_dir}}" -C "{{config}}" --output-on-failure --no-tests=error

# Launch the Win32 demo. On Visual Studio this uses the selected configuration.
run: build
    ./{{build_dir}}/{{config}}/aurelia_example.exe

clean:
    cmake -E rm -rf "{{build_dir}}"
