if(NOT DEFINED PROJECT_ROOT)
    message(FATAL_ERROR "PROJECT_ROOT must point to Aurelia's source root")
endif()
if(EXISTS "${PROJECT_ROOT}/include")
    message(FATAL_ERROR "The legacy include/ directory must not be restored")
endif()
foreach(component IN ITEMS Core/context Controls/controls Layout/layout Draw/draw Render/renderer
        Animation/animation Animation/search_reveal Animation/popup_motion Scroll/scrollbar Style/ui_mode Notifications/toast Fonts/font Effects/effect_plan Effects/composition_plan Layout/flex_grid Layout/layout_tree Window/window Svg/svg)
    foreach(extension IN ITEMS hpp cpp)
        if(NOT EXISTS "${PROJECT_ROOT}/src/${component}.${extension}")
            message(FATAL_ERROR "Missing co-located component: src/${component}.${extension}")
        endif()
    endforeach()
endforeach()
foreach(extra IN ITEMS Effects/D3D11/effect_backend.hpp Effects/D3D11/effect_backend.cpp
        Effects/D3D11/blur.hlsl tests/Effects/effect_plan_tests.cpp
        tests/Effects/shader_compile_tests.cpp tests/Window/window_tests.cpp
        tests/Window/window_motion_tests.cpp tests/Window/window_controls_tests.cpp
        tests/Controls/control_math_tests.cpp tests/Controls/controls_tests.cpp
        tests/Scroll/scrollbar_tests.cpp tests/Scroll/scrollbar_integration_tests.cpp
        tests/Layout/flex_grid_tests.cpp tests/Layout/layout_tree_tests.cpp tests/Animation/popup_motion_tests.cpp
        tests/Effects/composition_plan_tests.cpp)
    if(NOT EXISTS "${PROJECT_ROOT}/${extra}" AND NOT EXISTS "${PROJECT_ROOT}/src/${extra}")
        message(FATAL_ERROR "Missing effects foundation: ${extra}")
    endif()
endforeach()
foreach(header IN ITEMS
        aurelia.hpp
        Draw/draw_spec.hpp Draw/draw_style.hpp
        Utils/types.hpp Utils/geometry.hpp
        Widgets/widget.hpp Style/theme.hpp Fonts/font.hpp
        Animation/animation.hpp Notifications/toast.hpp)
    if(NOT EXISTS "${PROJECT_ROOT}/src/${header}")
        message(FATAL_ERROR "Missing public header: src/${header}")
    endif()
endforeach()
file(GLOB_RECURSE source_files
    "${PROJECT_ROOT}/src/*.hpp" "${PROJECT_ROOT}/src/*.cpp"
    "${PROJECT_ROOT}/tests/*.cpp" "${PROJECT_ROOT}/examples/*.cpp")
foreach(source IN LISTS source_files)
    file(STRINGS "${source}" legacy_includes REGEX "#include[ \t]*[<\"]aurelia/")
    if(legacy_includes)
        message(FATAL_ERROR "Legacy include found in ${source}: ${legacy_includes}")
    endif()
endforeach()
message(STATUS "Aurelia source-layout checks passed")
