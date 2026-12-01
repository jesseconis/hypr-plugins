cmake_minimum_required(VERSION 3.20)
project(hyprshaders-transitions LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(PkgConfig REQUIRED)
pkg_check_modules(HYPRLAND REQUIRED hyprland)
pkg_check_modules(GLESV2 REQUIRED glesv2)
pkg_check_modules(PIXMAN REQUIRED pixman-1)
pkg_check_modules(LIBDRM REQUIRED libdrm)

add_library(hyprshaders-transitions SHARED
    src/main.cpp
    src/TransitionManager.cpp
    src/TransitionPassElement.cpp
    src/TransitionShader.cpp
)

set_target_properties(hyprshaders-transitions PROPERTIES
    PREFIX ""
    OUTPUT_NAME "hyprshaders-transitions"
)

target_include_directories(hyprshaders-transitions PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_include_directories(hyprshaders-transitions SYSTEM PRIVATE
    ${HYPRLAND_INCLUDE_DIRS}
    ${GLESV2_INCLUDE_DIRS}
    ${PIXMAN_INCLUDE_DIRS}
    ${LIBDRM_INCLUDE_DIRS}
)

target_compile_definitions(hyprshaders-transitions PRIVATE
    WLR_USE_UNSTABLE
)

target_compile_options(hyprshaders-transitions PRIVATE
    ${HYPRLAND_CFLAGS_OTHER}
    -Wall
    -Wextra
    -Wno-unused-parameter
    -fPIC
    -fno-gnu-unique
)

target_link_libraries(hyprshaders-transitions PRIVATE
    ${GLESV2_LIBRARIES}
)

# Standalone unit test for timeline math and GLSL shader export (no Hyprland linkage needed)
option(BUILD_TESTS "Build standalone timeline and shader tests" ON)
if(BUILD_TESTS)
    add_executable(test_timeline tests/test_timeline.cpp)
    target_include_directories(test_timeline PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_compile_options(test_timeline PRIVATE -Wall -Wextra -Werror)
endif()

# Headless EGL/GLES3 static asset & WebGL2 manifest generator (reuses TransitionShader.cpp directly)
option(BUILD_SHOWCASE "Build headless EGL showcase renderer" ON)
if(BUILD_SHOWCASE)
    pkg_check_modules(EGL REQUIRED egl)
    pkg_check_modules(LIBPNG REQUIRED libpng)
    pkg_check_modules(HYPRUTILS REQUIRED hyprutils)

    add_executable(render_showcase
        tools/render_showcase.cpp
        src/TransitionShader.cpp
    )
    target_compile_definitions(render_showcase PRIVATE HYPRTRANSITIONS_STANDALONE)
    target_include_directories(render_showcase PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_include_directories(render_showcase SYSTEM PRIVATE
        ${EGL_INCLUDE_DIRS}
        ${GLESV2_INCLUDE_DIRS}
        ${LIBPNG_INCLUDE_DIRS}
        ${HYPRUTILS_INCLUDE_DIRS}
    )
    target_compile_options(render_showcase PRIVATE -Wall -Wextra -Wno-unused-parameter)
    target_link_libraries(render_showcase PRIVATE
        ${EGL_LIBRARIES}
        ${GLESV2_LIBRARIES}
        ${LIBPNG_LIBRARIES}
        ${HYPRUTILS_LIBRARIES}
    )
endif()
