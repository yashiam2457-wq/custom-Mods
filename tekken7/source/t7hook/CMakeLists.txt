cmake_minimum_required(VERSION 3.20)
project(T7Hook LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

file(GLOB_RECURSE T7HOOK_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/dllmain.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/pch.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/gui/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/helper/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/minhook/src/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/minhook/src/hde/*.c"
    "${CMAKE_CURRENT_SOURCE_DIR}/plugin/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tekken/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/unreal/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/utils/*.cpp"
)

add_library(T7Hook SHARED ${T7HOOK_SOURCES})

target_include_directories(T7Hook PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/gui/imgui"
    "${CMAKE_CURRENT_SOURCE_DIR}/minhook/include"
)

target_compile_definitions(T7Hook PRIVATE
    _CRT_SECURE_NO_WARNINGS
    _USE_MATH_DEFINES
    T7HOOK_EXPORTS
    _WINDOWS
    _USRDLL
    _CPPUNWIND
)

if(MINGW)
    target_compile_options(T7Hook PRIVATE
        -Wno-write-strings
        -Wno-unknown-pragmas
        -Wno-attributes
        -Wno-narrowing
        -fpermissive
    )
    target_link_options(T7Hook PRIVATE
        -static-libgcc
        -static-libstdc++
        -Wl,-Bstatic -lstdc++ -lpthread -Wl,-Bdynamic
    )
endif()

target_link_libraries(T7Hook PRIVATE
    d3d11
    d3dcompiler
    dxgi
    dwmapi
    uuid
    user32
    gdi32
    kernel32
)

set_target_properties(T7Hook PROPERTIES
    PREFIX ""
    OUTPUT_NAME "T7Hook"
    SUFFIX ".asi"
)
