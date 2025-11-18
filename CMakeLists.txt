cmake_minimum_required(VERSION 3.16)
project(miles_2go VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(MILES2GO_ENABLE_WARNINGS "Enable strict compiler warnings" ON)

add_executable(miles2go_cli
    src/main.cpp
    src/fit_processor.cpp
)

option(MILES2GO_ENABLE_QT_GUI "Build the Qt GUI viewer" ON)

target_include_directories(miles2go_cli
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include
)

if(MILES2GO_ENABLE_WARNINGS)
    if(MSVC)
        target_compile_options(miles2go_cli PRIVATE /W4 /permissive-)
    else()
        target_compile_options(miles2go_cli PRIVATE -Wall -Wextra -Wpedantic)
    endif()
endif()

if(MSVC)
    target_compile_definitions(miles2go_cli PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

# Optional Qt GUI target
if(MILES2GO_ENABLE_QT_GUI)
    find_package(Qt6 COMPONENTS Widgets Sql QUIET)
    if(NOT Qt6_FOUND)
        find_package(Qt5 COMPONENTS Widgets Sql QUIET)
    endif()

    if(Qt6_FOUND OR Qt5_FOUND)
        if(Qt6_FOUND)
            set(_qt_namespace Qt6)
        else()
            set(_qt_namespace Qt5)
        endif()

        add_executable(miles2go_gui
            src/gui_main.cpp
            src/fit_processor.cpp
        )

        target_include_directories(miles2go_gui
            PRIVATE
                ${CMAKE_CURRENT_SOURCE_DIR}/include
        )

        target_link_libraries(miles2go_gui
            PRIVATE
                ${_qt_namespace}::Widgets
                ${_qt_namespace}::Sql
        )

        if(MILES2GO_ENABLE_WARNINGS)
            if(MSVC)
                target_compile_options(miles2go_gui PRIVATE /W4 /permissive-)
            else()
                target_compile_options(miles2go_gui PRIVATE -Wall -Wextra -Wpedantic)
            endif()
        endif()

        if(MSVC)
            target_compile_definitions(miles2go_gui PRIVATE _CRT_SECURE_NO_WARNINGS)
        endif()
    else()
        message(STATUS "Qt not found; GUI target will not be built. Set MILES2GO_ENABLE_QT_GUI=OFF to silence.")
    endif()
endif()
