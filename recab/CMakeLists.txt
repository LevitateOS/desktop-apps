cmake_minimum_required(VERSION 3.21)
project(recab-gui VERSION 0.7.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# The stories (--shots and what goes with it) are for developers working from a
# checkout. The OS builder configures with -DLEVITATE_STORIES=OFF: the story
# sources are then not compiled and the options do not exist in the program.
option(LEVITATE_STORIES "Compile the screenshot/story mode (--shots)" ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg)

qt_add_executable(recab-gui
    src/main.cpp
    src/status.cpp
    src/states.cpp
    src/client.cpp
    src/pages.cpp
    src/dialog.cpp
    src/widgets.cpp
    src/window.cpp
    ../kit/parts.cpp
    ../kit/look.cpp
    ../kit/run.cpp
    ../kit/words.cpp
    ../kit/page.cpp
    ../kit/refresh.cpp
    ../kit/closeguard.cpp
    ../kit/release.cpp
    ../kit/windowsize.cpp
    ../kit/frame.cpp
    ../kit/releasepage.cpp
    ../kit/help.cpp
    ../kit/firstrun.cpp
    ../kit/firewall.cpp
)
if(LEVITATE_STORIES)
    target_sources(recab-gui PRIVATE
        src/shots.cpp
        ../kit/firewallstory.cpp
    )
else()
    target_compile_definitions(recab-gui PRIVATE LEVITATE_NO_STORIES)
endif()
target_include_directories(recab-gui PRIVATE ../kit)
# An update can give a system this program before its newer Qt (section 6,
# "Updating from 1.0 takes two steps", of
# https://github.com/LevitateOS/LevitateOS/blob/master/docs/release-engineering.md).
# Without Qt's version mark it starts with the older one; so it calls nothing that
# is newer than the find_package version above.
target_compile_definitions(recab-gui PRIVATE QT_NO_VERSION_TAGGING)
target_compile_options(recab-gui PRIVATE -Wall -Wextra)
# A state that recab names and the table has no row for does not compile.
set_source_files_properties(src/states.cpp PROPERTIES COMPILE_OPTIONS "-Werror=switch")
target_link_libraries(recab-gui PRIVATE Qt6::Widgets Qt6::Svg)

# The BLOODLOSS look (../kit/blood), off unless -DLEVITATE_BLOODLOSS=ON.
include(../kit/blood/blood.cmake)
levitate_blood(recab-gui src/blood/shared.cpp src/blood/home.cpp src/blood/pages.cpp)

include(GNUInstallDirs)
install(TARGETS recab-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.levitateos.recab.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ../icons/org.levitateos.recab.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/org.levitateos.recab.policy DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
