cmake_minimum_required(VERSION 3.21)
project(recipe-gui VERSION 0.4 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# The stories (--shots and what goes with it) are for developers working from a
# checkout. The OS builder configures with -DLEVITATE_STORIES=OFF: the story
# sources are then not compiled and the options do not exist in the program.
option(LEVITATE_STORIES "Compile the screenshot/story mode (--shots)" ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Svg)

qt_add_executable(recipe-gui
    src/main.cpp
    src/model.cpp
    src/client.cpp
    ../kit/parts.cpp
    ../kit/look.cpp
    ../kit/run.cpp
    ../kit/words.cpp
    ../kit/page.cpp
    ../kit/refresh.cpp
    ../kit/closeguard.cpp
    ../kit/frame.cpp
    ../kit/release.cpp
    ../kit/releasepage.cpp
    ../kit/windowsize.cpp
    ../kit/help.cpp
    ../kit/firstrun.cpp
    src/pages.cpp
    src/sources.cpp
    src/sourceview.cpp
    src/storage.cpp
    src/window.cpp
)
if(LEVITATE_STORIES)
    target_sources(recipe-gui PRIVATE
        src/shots.cpp
        ../kit/helpstory.cpp
    )
else()
    target_compile_definitions(recipe-gui PRIVATE LEVITATE_NO_STORIES)
endif()
target_include_directories(recipe-gui PRIVATE ../kit)
target_compile_options(recipe-gui PRIVATE -Wall -Wextra)
target_link_libraries(recipe-gui PRIVATE Qt6::Widgets Qt6::Svg)

# The BloodLoss look (../kit/blood), off unless -DLEVITATE_BLOODLOSS=ON.
include(../kit/blood/blood.cmake)
levitate_blood(recipe-gui src/blood/browse.cpp src/blood/installed.cpp src/blood/views.cpp src/blood/run.cpp src/blood/sources.cpp)

include(GNUInstallDirs)
install(TARGETS recipe-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.levitateos.recipe.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ../icons/org.levitateos.recipe.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES data/org.levitateos.recipe.policy DESTINATION ${CMAKE_INSTALL_DATADIR}/polkit-1/actions)
