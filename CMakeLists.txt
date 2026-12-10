cmake_minimum_required(VERSION 3.16)
project(piano VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Multimedia)
qt_standard_project_setup()

qt_add_executable(piano
    main.cpp
    mainwindow.cpp
    mainwindow.h
    piano.h
    pian.cpp
)

target_link_libraries(piano PRIVATE Qt6::Widgets Qt6::Multimedia)