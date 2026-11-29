cmake_minimum_required(VERSION 3.21)
project(Aurelia VERSION 0.4.0 LANGUAGES CXX)

set(AURELIA_IMGUI_DIR "" CACHE PATH "Optional path to a Dear ImGui v1.92.9b checkout")
set(AURELIA_IMGUI_TARGET "" CACHE STRING "Existing Dear ImGui v1.92.9b target")

set(AURELIA_WINDOWS_DEFAULT OFF)
if(WIN32 AND PROJECT_IS_TOP_LEVEL)
    set(AURELIA_WINDOWS_DEFAULT ON)
endif()
option(AURELIA_ENABLE_D3D11_EFFECTS "Build optional D3D11 effects" ${AURELIA_WINDOWS_DEFAULT})
set(AURELIA_EXAMPLE_DEFAULT OFF)
if(AURELIA_WINDOWS_DEFAULT AND AURELIA_ENABLE_D3D11_EFFECTS AND NOT AURELIA_IMGUI_TARGET)
    set(AURELIA_EXAMPLE_DEFAULT ON)
endif()
option(AURELIA_BUILD_EXAMPLE "Build the Win32 + D3D11 example" ${AURELIA_EXAMPLE_DEFAULT})
option(AURELIA_BUILD_TESTS "Build unit tests" ${PROJECT_IS_TOP_LEVEL})
option(AURELIA_ENABLE_GPU_SMOKE "Include native D3D11 startup smoke test (Windows only)" OFF)
option(AURELIA_IMGUI_DOCKING "Use Dear ImGui v1.92.9b-docking (also supports multi-viewports)" OFF)

if(CMAKE_CONFIGURATION_TYPES AND CMAKE_BUILD_TYPE)
    message(STATUS "Multi-config generator ignores CMAKE_BUILD_TYPE; use --config when building/testing")
endif()

if(AURELIA_ENABLE_GPU_SMOKE AND
   (NOT WIN32 OR NOT AURELIA_BUILD_EXAMPLE OR NOT AURELIA_BUILD_TESTS OR NOT AURELIA_ENABLE_D3D11_EFFECTS))
    message(FATAL_ERROR "GPU smoke needs the Windows demo, D3D11 effects, and tests")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
set(AURELIA_INSTALL_TARGETS aurelia aurelia_effects_plan)

if(AURELIA_IMGUI_TARGET)
    if(NOT TARGET "${AURELIA_IMGUI_TARGET}")
        message(FATAL_ERROR "AURELIA_IMGUI_TARGET must name an existing CMake target")
    endif()
    set(AURELIA_IMGUI_SOURCE "${AURELIA_IMGUI_DIR}")
    set(AURELIA_PACKAGE_EXTERNAL_IMGUI "${AURELIA_IMGUI_TARGET}")
else()
    if(AURELIA_IMGUI_DIR)
        set(AURELIA_IMGUI_SOURCE "${AURELIA_IMGUI_DIR}")
    elseif(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/imgui/imgui.h")
        set(AURELIA_IMGUI_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/external/imgui")
    else()
        include(FetchContent)
        set(AURELIA_IMGUI_TAG v1.92.9b)
        if(AURELIA_IMGUI_DOCKING)
            set(AURELIA_IMGUI_TAG v1.92.9b-docking)
        endif()
        FetchContent_Declare(aurelia_imgui_source
            GIT_REPOSITORY https://github.com/ocornut/imgui.git
            GIT_TAG ${AURELIA_IMGUI_TAG}
            GIT_SHALLOW TRUE
        )
        FetchContent_MakeAvailable(aurelia_imgui_source)
        set(AURELIA_IMGUI_SOURCE "${aurelia_imgui_source_SOURCE_DIR}")
    endif()

    add_library(aurelia_imgui STATIC
        "${AURELIA_IMGUI_SOURCE}/imgui.cpp"
        "${AURELIA_IMGUI_SOURCE}/imgui_draw.cpp"
        "${AURELIA_IMGUI_SOURCE}/imgui_tables.cpp"
        "${AURELIA_IMGUI_SOURCE}/imgui_widgets.cpp"
    )
    add_library(aurelia::imgui ALIAS aurelia_imgui)
    set_target_properties(aurelia_imgui PROPERTIES POSITION_INDEPENDENT_CODE ON EXPORT_NAME imgui)
    target_compile_features(aurelia_imgui PUBLIC cxx_std_20)
    target_include_directories(aurelia_imgui PUBLIC
        "$<BUILD_INTERFACE:${AURELIA_IMGUI_SOURCE}>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/aurelia/imgui>")
    list(APPEND AURELIA_INSTALL_TARGETS aurelia_imgui)
    install(FILES
        "${AURELIA_IMGUI_SOURCE}/imgui.h"
        "${AURELIA_IMGUI_SOURCE}/imgui_internal.h"
        "${AURELIA_IMGUI_SOURCE}/imconfig.h"
        "${AURELIA_IMGUI_SOURCE}/imstb_rectpack.h"
        "${AURELIA_IMGUI_SOURCE}/imstb_textedit.h"
        "${AURELIA_IMGUI_SOURCE}/imstb_truetype.h"
        "${AURELIA_IMGUI_SOURCE}/LICENSE.txt"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/aurelia/imgui")
endif()

function(aurelia_public_headers target)
    set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)
    target_include_directories(${target} PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/aurelia>")
endfunction()

# Share the planner with backend-only consumers.
add_library(aurelia_effects_plan STATIC
    src/Aurelia/Renderer/effects.cpp)
add_library(Aurelia::EffectsPlan ALIAS aurelia_effects_plan)
target_compile_features(aurelia_effects_plan PUBLIC cxx_std_20)
aurelia_public_headers(aurelia_effects_plan)

add_library(aurelia STATIC
    src/Aurelia/context.cpp
    src/Aurelia/input.cpp
    src/Aurelia/Layout/virtual.cpp
    src/Aurelia/Style/motion.cpp
    src/Aurelia/Extensions/inspector.cpp
    src/Aurelia/Extensions/markdown.cpp
    src/Aurelia/controls.cpp
    src/Aurelia/controls_ui.cpp
    src/Aurelia/animation.cpp
    src/Aurelia/search_reveal.cpp
    src/Aurelia/popup_motion.cpp
    src/Aurelia/scrollbar.cpp
    src/Aurelia/scroll_area.cpp
    src/Aurelia/Style/ui_mode.cpp
    src/Aurelia/toast.cpp
    src/Aurelia/Style/font.cpp
    src/Aurelia/Layout/layout.cpp
    src/Aurelia/Layout/flex_grid.cpp
    src/Aurelia/Layout/layout_tree.cpp
    src/Aurelia/window.cpp
    src/Aurelia/workspace.cpp
    src/Aurelia/Renderer/draw.cpp
    src/Aurelia/Renderer/ImGui/renderer.cpp
)
add_library(Aurelia::Aurelia ALIAS aurelia)
target_compile_features(aurelia PUBLIC cxx_std_20)
target_compile_definitions(aurelia PRIVATE AURELIA_IMGUI_DOCKING=$<BOOL:${AURELIA_IMGUI_DOCKING}>)
aurelia_public_headers(aurelia)
add_library(aurelia::aurelia ALIAS aurelia)
add_library(aurelia::effects_plan ALIAS aurelia_effects_plan)
set_target_properties(aurelia_effects_plan PROPERTIES EXPORT_NAME effects_plan)
target_link_libraries(aurelia PUBLIC aurelia_effects_plan)
if(AURELIA_IMGUI_TARGET)
    target_link_libraries(aurelia PUBLIC
        "$<BUILD_INTERFACE:${AURELIA_IMGUI_TARGET}>"
        "$<INSTALL_INTERFACE:aurelia::host_imgui>")
else()
    target_link_libraries(aurelia PUBLIC aurelia_imgui)
endif()

include(cmake/AureliaSvg.cmake)

include(FetchContent)
FetchContent_Declare(aurelia_md4c
    GIT_REPOSITORY https://github.com/mity/md4c.git
    GIT_TAG release-0.5.3
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR aurelia-private-parser)
FetchContent_MakeAvailable(aurelia_md4c)
target_sources(aurelia PRIVATE "${aurelia_md4c_SOURCE_DIR}/src/md4c.c")
set_source_files_properties("${aurelia_md4c_SOURCE_DIR}/src/md4c.c" PROPERTIES COMPILE_DEFINITIONS "md_parse=aurelia_md_parse")
target_include_directories(aurelia PRIVATE "${aurelia_md4c_SOURCE_DIR}/src")
install(FILES "${aurelia_md4c_SOURCE_DIR}/LICENSE.md"
    DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/Aurelia" RENAME MD4C-LICENSE.md)

# Keep Windows graphics dependencies out of the core.
if(AURELIA_ENABLE_D3D11_EFFECTS)
    if(NOT WIN32)
        message(FATAL_ERROR "D3D11 effects require Windows")
    endif()
    add_library(aurelia_effects_dx11 STATIC src/Aurelia/Renderer/D3D11/effect_backend.cpp)
    add_library(Aurelia::EffectsD3D11 ALIAS aurelia_effects_dx11)
    add_library(aurelia::effects_d3d11 ALIAS aurelia_effects_dx11)
    set_target_properties(aurelia_effects_dx11 PROPERTIES EXPORT_NAME effects_d3d11)
    list(APPEND AURELIA_INSTALL_TARGETS aurelia_effects_dx11)
    install(FILES src/Aurelia/Renderer/D3D11/Assets/blur.hlsl DESTINATION "${CMAKE_INSTALL_DATADIR}/aurelia")
    target_compile_features(aurelia_effects_dx11 PUBLIC cxx_std_20)
    aurelia_public_headers(aurelia_effects_dx11)
    target_link_libraries(aurelia_effects_dx11 PUBLIC Aurelia::EffectsPlan PRIVATE d3d11 d3dcompiler)
endif()

if(AURELIA_BUILD_EXAMPLE)
    if(NOT AURELIA_ENABLE_D3D11_EFFECTS OR NOT EXISTS "${AURELIA_IMGUI_SOURCE}/backends/imgui_impl_dx11.cpp")
        message(FATAL_ERROR "The example needs D3D11 effects and ImGui backend sources (AURELIA_IMGUI_DIR)")
    endif()
    add_executable(aurelia_example WIN32
        examples/win32_dx11/main.cpp
        examples/win32_dx11/demo_ui.cpp
        examples/win32_dx11/demo_model.cpp
        examples/win32_dx11/backdrop.cpp
        "${AURELIA_IMGUI_SOURCE}/backends/imgui_impl_win32.cpp"
        "${AURELIA_IMGUI_SOURCE}/backends/imgui_impl_dx11.cpp"
    )
    target_include_directories(aurelia_example PRIVATE "${AURELIA_IMGUI_SOURCE}/backends")
    target_link_libraries(aurelia_example PRIVATE Aurelia::Aurelia Aurelia::EffectsD3D11 d3d11 dxgi dwmapi imm32)
    target_sources(aurelia_example PRIVATE examples/win32_dx11/svg_gallery.cpp)
endif()

if(AURELIA_BUILD_TESTS)
    enable_testing()
    # Check demo API usage even without the Win32 backend.
    if(NOT TARGET aurelia_example)
        add_library(aurelia_demo_ui_compile OBJECT examples/win32_dx11/demo_ui.cpp)
        target_link_libraries(aurelia_demo_ui_compile PRIVATE Aurelia::Aurelia)
    endif()
    add_test(NAME aurelia_structure
        COMMAND "${CMAKE_COMMAND}" "-DPROJECT_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/Structure/check_layout.cmake")
    # Pure CPU math QA intentionally does not link ImGui or D3D11.
    add_executable(aurelia_control_math_tests
        src/Aurelia/controls.cpp tests/Widgets/control_math_tests.cpp)
    target_compile_features(aurelia_control_math_tests PRIVATE cxx_std_20)
    target_include_directories(aurelia_control_math_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    add_test(NAME aurelia_control_math_tests COMMAND aurelia_control_math_tests)

    add_executable(aurelia_search_reveal_tests
        tests/Animation/search_reveal_tests.cpp src/Aurelia/search_reveal.cpp)
    target_compile_features(aurelia_search_reveal_tests PRIVATE cxx_std_20)
    target_include_directories(aurelia_search_reveal_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    add_test(NAME aurelia_search_reveal_tests COMMAND aurelia_search_reveal_tests)

    add_executable(aurelia_scrollbar_tests
        tests/Window/scrollbar_tests.cpp src/Aurelia/scrollbar.cpp)
    target_compile_features(aurelia_scrollbar_tests PRIVATE cxx_std_20)
    target_include_directories(aurelia_scrollbar_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    add_test(NAME aurelia_scrollbar_tests COMMAND aurelia_scrollbar_tests)

    add_executable(aurelia_scrollbar_integration_tests tests/Window/scrollbar_integration_tests.cpp)
    target_link_libraries(aurelia_scrollbar_integration_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_scrollbar_integration_tests COMMAND aurelia_scrollbar_integration_tests)
    set_tests_properties(aurelia_scrollbar_integration_tests PROPERTIES TIMEOUT 20)

    add_executable(aurelia_ui_mode_tests tests/Style/ui_mode_tests.cpp)
    target_link_libraries(aurelia_ui_mode_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_ui_mode_tests COMMAND aurelia_ui_mode_tests)

    add_executable(aurelia_controls_tests tests/Widgets/controls_tests.cpp)
    target_link_libraries(aurelia_controls_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_controls_tests COMMAND aurelia_controls_tests)
    set_tests_properties(aurelia_controls_tests PROPERTIES TIMEOUT 20)

    add_executable(aurelia_tests tests/Core/context_layout_tests.cpp)
    target_link_libraries(aurelia_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_tests COMMAND aurelia_tests)

    add_executable(aurelia_window_tests tests/Window/window_tests.cpp)
    target_link_libraries(aurelia_window_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_window_tests COMMAND aurelia_window_tests)

    add_executable(aurelia_window_controls_tests tests/Window/window_controls_tests.cpp)
    target_link_libraries(aurelia_window_controls_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_window_controls_tests COMMAND aurelia_window_controls_tests)
    set_tests_properties(aurelia_window_controls_tests PROPERTIES TIMEOUT 20)

    add_executable(aurelia_window_motion_tests tests/Window/window_motion_tests.cpp)
    target_link_libraries(aurelia_window_motion_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_window_motion_tests COMMAND aurelia_window_motion_tests)

    add_executable(aurelia_draw_tests tests/Renderer/draw_tests.cpp)
    target_link_libraries(aurelia_draw_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_draw_tests COMMAND aurelia_draw_tests)

    # Compile public Geometry with Win32-style min/max macros already defined.
    add_executable(aurelia_minmax_macro_tests tests/Utils/minmax_macro_tests.cpp)
    target_link_libraries(aurelia_minmax_macro_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_minmax_macro_tests COMMAND aurelia_minmax_macro_tests)

    # Ensure the public Theme API remains compatible with Windows SDK `small` macro.
    add_executable(aurelia_small_macro_tests tests/Style/small_macro_tests.cpp)
    target_link_libraries(aurelia_small_macro_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_small_macro_tests COMMAND aurelia_small_macro_tests)

    add_executable(aurelia_draw_minmax_macro_tests tests/Renderer/draw_minmax_macro_tests.cpp)
    target_link_libraries(aurelia_draw_minmax_macro_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_draw_minmax_macro_tests COMMAND aurelia_draw_minmax_macro_tests)

    add_executable(aurelia_widget_tests tests/Widgets/widget_tests.cpp)
    target_link_libraries(aurelia_widget_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_widget_tests COMMAND aurelia_widget_tests)
    set_tests_properties(aurelia_widget_tests PROPERTIES TIMEOUT 20)

    add_executable(aurelia_interaction_regression_tests tests/Widgets/interaction_regression_tests.cpp)
    target_link_libraries(aurelia_interaction_regression_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_interaction_regression_tests COMMAND aurelia_interaction_regression_tests)
    set_tests_properties(aurelia_interaction_regression_tests PROPERTIES TIMEOUT 20)

    add_executable(aurelia_smoke tests/Smoke/smoke.cpp)
    target_link_libraries(aurelia_smoke PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_smoke COMMAND aurelia_smoke)
    set_tests_properties(aurelia_smoke PROPERTIES TIMEOUT 20)

    add_executable(aurelia_animation_tests tests/Animation/animation_tests.cpp)
    target_link_libraries(aurelia_animation_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_animation_tests COMMAND aurelia_animation_tests)

    add_executable(aurelia_toast_tests tests/Widgets/toast_tests.cpp)
    target_link_libraries(aurelia_toast_tests PRIVATE Aurelia::Aurelia)
    add_test(NAME aurelia_toast_tests COMMAND aurelia_toast_tests)

    add_executable(aurelia_demo_model_tests
        tests/Demo/demo_model_tests.cpp examples/win32_dx11/demo_model.cpp)
    target_compile_features(aurelia_demo_model_tests PRIVATE cxx_std_20)
    add_test(NAME aurelia_demo_model_tests COMMAND aurelia_demo_model_tests)

    add_executable(aurelia_flex_grid_tests tests/Layout/flex_grid_tests.cpp)
    target_link_libraries(aurelia_flex_grid_tests PRIVATE aurelia::aurelia)
    add_test(NAME aurelia_flex_grid_tests COMMAND aurelia_flex_grid_tests)

    add_executable(aurelia_layout_tree_tests tests/Layout/layout_tree_tests.cpp)
    target_link_libraries(aurelia_layout_tree_tests PRIVATE aurelia::aurelia)
    add_test(NAME aurelia_layout_tree_tests COMMAND aurelia_layout_tree_tests)

    add_executable(aurelia_popup_motion_tests tests/Animation/popup_motion_tests.cpp
        src/Aurelia/popup_motion.cpp)
    target_compile_features(aurelia_popup_motion_tests PRIVATE cxx_std_20)
    target_include_directories(aurelia_popup_motion_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
    add_test(NAME aurelia_popup_motion_tests COMMAND aurelia_popup_motion_tests)

    add_executable(aurelia_composition_plan_tests tests/Renderer/composition_plan_tests.cpp)
    target_link_libraries(aurelia_composition_plan_tests PRIVATE Aurelia::EffectsPlan)
    add_test(NAME aurelia_composition_plan_tests COMMAND aurelia_composition_plan_tests)

    add_executable(aurelia_effect_plan_tests tests/Renderer/effect_plan_tests.cpp)
    target_link_libraries(aurelia_effect_plan_tests PRIVATE Aurelia::EffectsPlan)
    add_test(NAME aurelia_effect_plan_tests COMMAND aurelia_effect_plan_tests)

    if(AURELIA_ENABLE_D3D11_EFFECTS)
        add_executable(aurelia_shader_compile_tests tests/Renderer/shader_compile_tests.cpp)
        # Exercise the EffectsD3D11 -> EffectsPlan link.
        target_link_libraries(aurelia_shader_compile_tests PRIVATE Aurelia::EffectsD3D11)
        add_test(NAME aurelia_shader_compile_tests COMMAND aurelia_shader_compile_tests)
        add_executable(aurelia_d3d11_state_tests tests/Renderer/d3d11_state_tests.cpp)
        target_link_libraries(aurelia_d3d11_state_tests PRIVATE aurelia::effects_d3d11 d3d11)
        add_test(NAME aurelia_d3d11_state_tests COMMAND aurelia_d3d11_state_tests)
        set_tests_properties(aurelia_d3d11_state_tests PROPERTIES TIMEOUT 30)
    endif()

    add_executable(aurelia_lifecycle_tests tests/Core/lifecycle_tests.cpp)
    target_link_libraries(aurelia_lifecycle_tests PRIVATE aurelia::aurelia)
    add_test(NAME aurelia_lifecycle_tests COMMAND aurelia_lifecycle_tests)

    add_executable(aurelia_svg_tests tests/Extensions/svg_tests.cpp)
    target_link_libraries(aurelia_svg_tests PRIVATE aurelia::svg)
    add_test(NAME aurelia_svg_tests COMMAND aurelia_svg_tests)
    if(AURELIA_ENABLE_D3D11_EFFECTS)
        add_executable(aurelia_svg_dx11_tests tests/Extensions/svg_dx11_tests.cpp)
        target_include_directories(aurelia_svg_dx11_tests PRIVATE examples/win32_dx11)
        target_link_libraries(aurelia_svg_dx11_tests PRIVATE aurelia::svg d3d11)
        add_test(NAME aurelia_svg_dx11_tests COMMAND aurelia_svg_dx11_tests)
    endif()

    if(WIN32)
        add_library(aurelia_test_plugin SHARED tests/Embedding/plugin.cpp)
        target_link_libraries(aurelia_test_plugin PRIVATE aurelia::aurelia)
        target_compile_definitions(aurelia_test_plugin PRIVATE AURELIA_TEST_SVG)
        add_executable(aurelia_dll_reload_tests tests/Embedding/plugin_host.cpp)
        if(MINGW)
            target_link_options(aurelia_dll_reload_tests PRIVATE -municode)
        endif()
        add_test(NAME aurelia_dll_reload_tests
            COMMAND aurelia_dll_reload_tests "$<TARGET_FILE:aurelia_test_plugin>")
    endif()

    add_executable(aurelia_gallery_api_tests tests/Widgets/gallery_api_tests.cpp)
    target_link_libraries(aurelia_gallery_api_tests PRIVATE aurelia::aurelia)
    add_test(NAME aurelia_gallery_api_tests COMMAND aurelia_gallery_api_tests)
    set_tests_properties(aurelia_gallery_api_tests PROPERTIES TIMEOUT 20)

    add_executable(aurelia_next_api_tests tests/Widgets/next_api_tests.cpp)
    target_link_libraries(aurelia_next_api_tests PRIVATE aurelia::aurelia)
    add_test(NAME aurelia_next_api_tests COMMAND aurelia_next_api_tests)
    set_tests_properties(aurelia_next_api_tests PROPERTIES TIMEOUT 20)

    add_executable(aurelia_pipeline_tests tests/Core/pipeline_tests.cpp)
    target_link_libraries(aurelia_pipeline_tests PRIVATE aurelia::aurelia)
    add_test(NAME aurelia_pipeline_tests COMMAND aurelia_pipeline_tests)
    set_tests_properties(aurelia_pipeline_tests PROPERTIES TIMEOUT 20)
    add_executable(aurelia_workspace_tests tests/Window/workspace_tests.cpp)
    target_link_libraries(aurelia_workspace_tests PRIVATE aurelia::aurelia)
    add_test(NAME aurelia_workspace_tests COMMAND aurelia_workspace_tests)
    set_tests_properties(aurelia_workspace_tests PROPERTIES TIMEOUT 20)

    add_executable(aurelia_productivity_tests tests/Extensions/productivity_tests.cpp)
    target_link_libraries(aurelia_productivity_tests PRIVATE aurelia::aurelia)
    add_test(NAME aurelia_productivity_tests COMMAND aurelia_productivity_tests)

    get_property(AURELIA_TEST_TARGETS DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(target IN LISTS AURELIA_TEST_TARGETS)
        if(target MATCHES "^aurelia_(.*tests|smoke)$")
            if(MSVC)
                target_compile_options(${target} PRIVATE /UNDEBUG)
            else()
                target_compile_options(${target} PRIVATE -UNDEBUG)
            endif()
        endif()
    endforeach()

    if(AURELIA_ENABLE_GPU_SMOKE)
        add_test(NAME aurelia_gpu_smoke COMMAND $<TARGET_FILE:aurelia_example> --smoke)
        add_test(NAME aurelia_gpu_smoke_no_blur COMMAND $<TARGET_FILE:aurelia_example> --smoke --no-blur)
        add_test(NAME aurelia_gpu_smoke_components COMMAND $<TARGET_FILE:aurelia_example> --smoke --page=1)
        add_test(NAME aurelia_gpu_smoke_legacy COMMAND $<TARGET_FILE:aurelia_example> --smoke --legacy-swap-chain)
        set_tests_properties(aurelia_gpu_smoke_legacy PROPERTIES TIMEOUT 30)
        if(AURELIA_IMGUI_DOCKING)
            add_test(NAME aurelia_gpu_smoke_viewports COMMAND $<TARGET_FILE:aurelia_example>
                --smoke --workspace --viewports --no-auto-merge --require-viewports)
            set_tests_properties(aurelia_gpu_smoke_viewports PROPERTIES TIMEOUT 30)
        endif()
        set_tests_properties(aurelia_gpu_smoke aurelia_gpu_smoke_no_blur aurelia_gpu_smoke_components
            PROPERTIES TIMEOUT 30)
    endif()
endif()

# Generate once per configuration so parallel targets share the shader.
if(AURELIA_ENABLE_D3D11_EFFECTS AND (AURELIA_BUILD_EXAMPLE OR AURELIA_BUILD_TESTS))
    if(CMAKE_CONFIGURATION_TYPES)
        set(AURELIA_SHADER_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/blur.hlsl")
    else()
        set(AURELIA_SHADER_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/blur.hlsl")
    endif()
    file(GENERATE OUTPUT "${AURELIA_SHADER_OUTPUT}"
        INPUT "${CMAKE_CURRENT_SOURCE_DIR}/src/Aurelia/Renderer/D3D11/Assets/blur.hlsl")
endif()


set(AURELIA_PACKAGE_DIR "${CMAKE_INSTALL_LIBDIR}/cmake/Aurelia")
install(TARGETS ${AURELIA_INSTALL_TARGETS} EXPORT AureliaTargets
    ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}/$<CONFIG>")
install(DIRECTORY src/ DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}/aurelia"
    FILES_MATCHING PATTERN "*.hpp" PATTERN "control_visuals.hpp" EXCLUDE)
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/Aurelia")
install(EXPORT AureliaTargets NAMESPACE aurelia:: DESTINATION "${AURELIA_PACKAGE_DIR}")
configure_package_config_file(cmake/AureliaConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/AureliaConfig.cmake"
    INSTALL_DESTINATION "${AURELIA_PACKAGE_DIR}" PATH_VARS CMAKE_INSTALL_DATADIR)
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/AureliaConfigVersion.cmake"
    COMPATIBILITY SameMinorVersion)
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/AureliaConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/AureliaConfigVersion.cmake"
    DESTINATION "${AURELIA_PACKAGE_DIR}")
