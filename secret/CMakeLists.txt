cmake_minimum_required(VERSION 3.21)
project(recsecret-ask VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(LEVITATE_STORIES "Compile the screenshot/story mode (--shots)" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg)

qt_add_executable(recsecret-ask
    src/main.cpp
    ../kit/parts.cpp
    ../kit/look.cpp
    ../kit/words.cpp
)
target_include_directories(recsecret-ask PRIVATE ../kit)
target_compile_definitions(recsecret-ask PRIVATE QT_NO_VERSION_TAGGING)
target_compile_options(recsecret-ask PRIVATE -Wall -Wextra)
target_link_libraries(recsecret-ask PRIVATE Qt6::Widgets Qt6::Svg)

# The BLOODLOSS look (../kit/blood), off unless -DLEVITATE_BLOODLOSS=ON.
include(../kit/blood/blood.cmake)
levitate_blood(recsecret-ask)

include(GNUInstallDirs)
install(TARGETS recsecret-ask RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
