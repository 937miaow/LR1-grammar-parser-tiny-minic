cmake_minimum_required(VERSION 3.21)

project(Task2 VERSION 1.0 LANGUAGES CXX)

set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(TASK2_SOURCES
    src/main.cpp
    src/mainwindow.cpp
    src/core/grammar.cpp
    src/core/first_follow.cpp
    src/core/lr0.cpp
    src/core/lr1.cpp
    src/core/myparser.cpp
    src/core/quadruple.cpp
    src/core/syntax_tree.cpp
)

set(TASK2_HEADERS
    include/mainwindow.h
    include/core/grammar.h
    include/core/first_follow.h
    include/core/lr0.h
    include/core/lr1.h
    include/core/myparser.h
    include/core/token.h
    include/core/syntax_tree.h
    include/core/quadruple.h
)

set(TASK2_UI
    src/mainwindow.ui
)

qt_add_executable(Task2
    MANUAL_FINALIZATION
    ${TASK2_SOURCES}
    ${TASK2_HEADERS}
    ${TASK2_UI}
)

target_include_directories(Task2 PRIVATE include)

target_link_libraries(Task2 PRIVATE Qt6::Widgets)

set_target_properties(Task2 PROPERTIES
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
    AUTOMOC TRUE
    AUTOUIC TRUE
    AUTORCC TRUE
)

include(GNUInstallDirs)
install(TARGETS Task2
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

qt_finalize_executable(Task2)
