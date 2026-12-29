cmake_minimum_required(VERSION 3.21)
project(disk-gui VERSION 0.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# The stories (--shots and what goes with it) are for developers working from a
# checkout. The OS builder configures with -DLEVITATE_STORIES=OFF: the story
# sources are then not compiled and the options do not exist in the program.
option(LEVITATE_STORIES "Compile the screenshot/story mode (--shots)" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg)

qt_add_executable(disk-gui
    src/main.cpp
    src/scan.cpp
    src/mess.cpp
    src/map.cpp
    src/pages.cpp
    src/disk.cpp
    src/browse.cpp
    src/rules.cpp
    src/systems.cpp
    src/window.cpp
    ../kit/parts.cpp
    ../kit/look.cpp
    ../kit/run.cpp
    ../kit/words.cpp
    ../kit/page.cpp
    ../kit/refresh.cpp
    ../kit/closeguard.cpp
    ../kit/before.cpp
    ../kit/frame.cpp
    ../kit/release.cpp
    ../kit/releasepage.cpp
    ../kit/windowsize.cpp
    ../kit/help.cpp
    ../kit/firstrun.cpp
)
if(LEVITATE_STORIES)
    target_sources(disk-gui PRIVATE
        src/shots.cpp
        ../kit/helpstory.cpp
    )
else()
    target_compile_definitions(disk-gui PRIVATE LEVITATE_NO_STORIES)
endif()
target_include_directories(disk-gui PRIVATE ../kit)
target_compile_options(disk-gui PRIVATE -Wall -Wextra)
target_link_libraries(disk-gui PRIVATE Qt6::Widgets Qt6::Svg)

# The BLOODLOSS look (../kit/blood), off unless -DLEVITATE_BLOODLOSS=ON.
include(../kit/blood/blood.cmake)
levitate_blood(disk-gui src/blood/pieces.cpp src/blood/disk.cpp src/blood/map.cpp src/blood/systems.cpp)

include(GNUInstallDirs)
install(TARGETS disk-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.levitateos.disk.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ../icons/org.levitateos.disk.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
