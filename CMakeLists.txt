cmake_minimum_required(VERSION 3.16)
project(waffle VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    add_compile_options(/Zc:__cplusplus /permissive- /W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Qt 6 only (the code uses Qt6-only APIs such as the by-value QLabel::pixmap()).
find_package(Qt6 REQUIRED COMPONENTS Widgets)

set(CMAKE_AUTOMOC ON)

option(WAFFLE_SANITIZE "Build with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(WAFFLE_SANITIZE AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

option(WAFFLE_COVERAGE "Build with gcov coverage instrumentation" OFF)
if(WAFFLE_COVERAGE AND NOT MSVC)
    add_compile_options(--coverage -O0 -g)
    add_link_options(--coverage)
endif()

# The application logic lives in waffle_core so that the test executables can
# link it; the waffle executable keeps only main().
add_library(waffle_core STATIC
    appconfig.cpp appconfig.h
    casualhistory.cpp casualhistory.h
    imageloader.cpp imageloader.h messages.h
    imagecanvas.cpp imagecanvas.h imagewidget.cpp imagewidget.h zoommodel.cpp zoommodel.h
    bottombar.cpp bottombar.h
    fileactions.cpp fileactions.h
    imageformats.cpp imageformats.h
    platform.cpp platform.h
    imageviewer.cpp imageviewer.h
    imagelist.cpp imagelist.h
    startup.cpp startup.h
)
target_include_directories(waffle_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(waffle_core PUBLIC Qt6::Widgets)

add_executable(waffle WIN32 main.cpp)
target_link_libraries(waffle PRIVATE waffle_core)

option(WAFFLE_BUILD_TESTS "Build the test suites" ON)
if(WAFFLE_BUILD_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
