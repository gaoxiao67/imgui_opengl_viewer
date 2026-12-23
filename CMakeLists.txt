cmake_minimum_required(VERSION 3.24)

project(imgui_opengl_viewer VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

include(cmake/Dependencies.cmake)

find_package(OpenGL REQUIRED)

add_library(viewer_core STATIC
    src/core/src/LayerMetadata.cpp
    src/core/src/MeshBuilder.cpp
)
target_include_directories(viewer_core PUBLIC src/core/include)
target_compile_features(viewer_core PUBLIC cxx_std_20)

add_library(viewer_svg STATIC
    src/svg/src/SvgParser.cpp
)
target_include_directories(viewer_svg PUBLIC src/svg/include)
target_link_libraries(viewer_svg PUBLIC viewer_core tinyxml2)

add_library(viewer_txt STATIC
    src/txt/src/TriangleTextParser.cpp
)
target_include_directories(viewer_txt PUBLIC src/txt/include)
target_link_libraries(viewer_txt PUBLIC viewer_core)

add_library(viewer_render STATIC
    src/render/src/BatchRenderer.cpp
)
target_include_directories(viewer_render PUBLIC src/render/include)
target_link_libraries(viewer_render PUBLIC viewer_core libglew_static OpenGL::GL)

add_library(viewer_imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp"
)
target_include_directories(viewer_imgui SYSTEM PUBLIC
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
)
target_link_libraries(viewer_imgui PUBLIC glfw libglew_static)

add_library(viewer_ui STATIC
    src/ui/src/ViewerUi.cpp
)
target_include_directories(viewer_ui PUBLIC src/ui/include)
target_link_libraries(viewer_ui PUBLIC viewer_core viewer_imgui)

add_library(viewer_platform STATIC
    src/platform/src/ArkeIntegration.cpp
    src/platform/src/FileDialog.cpp
    src/platform/src/UserSettings.cpp
)
target_include_directories(viewer_platform PUBLIC src/platform/include)
target_link_libraries(viewer_platform PRIVATE viewer_core nlohmann_json::nlohmann_json)
if(WIN32)
    target_link_libraries(viewer_platform PRIVATE comdlg32 shell32 user32)
endif()

add_library(viewer_app STATIC
    src/app/Application.cpp
)
target_include_directories(viewer_app PUBLIC src/app)
target_link_libraries(viewer_app
    PUBLIC
        viewer_core
        viewer_svg
        viewer_txt
        viewer_render
        viewer_ui
        viewer_platform
    PRIVATE
        glfw
        viewer_imgui
)
target_compile_definitions(viewer_app PRIVATE
    VIEWER_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
)

add_executable(imgui_opengl_viewer src/main.cpp)
if(WIN32)
    set_target_properties(imgui_opengl_viewer PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
target_link_libraries(imgui_opengl_viewer PRIVATE viewer_app)

function(viewer_copy_mingw_runtime target)
    if(MINGW)
        get_filename_component(viewer_mingw_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(runtime_pattern "libstdc++-6.dll" "libgcc_s_*.dll" "libwinpthread-1.dll")
            file(GLOB viewer_runtime_dlls "${viewer_mingw_bin}/${runtime_pattern}")
            foreach(runtime_dll IN LISTS viewer_runtime_dlls)
                add_custom_command(TARGET ${target} POST_BUILD
                    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                            "${runtime_dll}"
                            "$<TARGET_FILE_DIR:${target}>"
                )
            endforeach()
        endforeach()
    endif()
endfunction()

viewer_copy_mingw_runtime(imgui_opengl_viewer)

add_custom_command(TARGET imgui_opengl_viewer POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/assets"
            "$<TARGET_FILE_DIR:imgui_opengl_viewer>/assets"
    COMMENT "Copying viewer assets"
)

option(VIEWER_BUILD_TESTS "Build lightweight viewer tests" ON)
if(VIEWER_BUILD_TESTS)
    enable_testing()
    add_executable(viewer_tests tests/ViewerTests.cpp)
    target_include_directories(viewer_tests PRIVATE src/platform/src)
    target_link_libraries(viewer_tests PRIVATE viewer_svg viewer_txt viewer_core viewer_platform)
    target_compile_definitions(viewer_tests PRIVATE
        VIEWER_ASSET_DIR="${CMAKE_CURRENT_SOURCE_DIR}/assets"
    )
    viewer_copy_mingw_runtime(viewer_tests)
    add_test(NAME viewer_tests COMMAND viewer_tests)
    set_tests_properties(viewer_tests PROPERTIES
        ENVIRONMENT "APPDATA=${CMAKE_BINARY_DIR}/test-appdata"
    )
endif()

if(MSVC)
    target_compile_options(viewer_core PRIVATE /W4 /permissive-)
    target_compile_options(viewer_svg PRIVATE /W4 /permissive-)
    target_compile_options(viewer_txt PRIVATE /W4 /permissive-)
    target_compile_options(viewer_render PRIVATE /W4 /permissive-)
    target_compile_options(viewer_ui PRIVATE /W4 /permissive-)
    target_compile_options(viewer_platform PRIVATE /W4 /permissive-)
    target_compile_options(viewer_app PRIVATE /W4 /permissive-)
else()
    target_compile_options(viewer_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(viewer_svg PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(viewer_txt PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(viewer_render PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(viewer_ui PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(viewer_platform PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(viewer_app PRIVATE -Wall -Wextra -Wpedantic)
endif()
