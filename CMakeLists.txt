cmake_minimum_required(VERSION 3.24)

project(Loom VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets)

qt_standard_project_setup()

qt_add_executable(loom
    src/app/main.cpp
    src/editor/CodeEditor.cpp
    src/editor/CodeEditor.h
    src/workbench/MainWindow.cpp
    src/workbench/MainWindow.h
    src/workbench/Theme.cpp
    src/workbench/Theme.h
)

target_include_directories(loom PRIVATE src)
target_link_libraries(loom PRIVATE Qt6::Widgets)

set_target_properties(loom PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
)
