# in case you don't want a DOS build
cmake_minimum_required(VERSION 3.10)
project(VOC2WAV LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

option(BUILD_FOR_WINXP "Configure build for Windows XP 32-bit" ON)

add_executable(${PROJECT_NAME} VOC2WAV.C)

if(MSVC)
    set_property(TARGET ${PROJECT_NAME} PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    target_compile_definitions(${PROJECT_NAME} PRIVATE _CRT_SECURE_NO_WARNINGS)

    if(BUILD_FOR_WINXP)
        target_compile_definitions(${PROJECT_NAME} PRIVATE
            _WIN32_WINNT=0x0501
            WINVER=0x0501
        )
        set_target_properties(${PROJECT_NAME} PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
    endif()
endif()
