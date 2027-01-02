# The BLOODLOSS look for one app: `levitate_blood(TARGET)`. With the option off
# (the default) nothing of it is compiled or linked, and `bloodLook()` is false
# at compile time. An app adds the pages it draws itself for this look after it:
#
#   levitate_blood(recipe-gui src/blood/browse.cpp)
option(LEVITATE_BLOODLOSS "Compile the BLOODLOSS look, taken on BLOODLOSS and with --look blood" OFF)

set(LEVITATE_BLOOD_DIR ${CMAKE_CURRENT_LIST_DIR})

function(levitate_blood target)
    if(NOT LEVITATE_BLOODLOSS)
        # `bloodLook()` is `consteval false` without LEVITATE_BLOODLOSS, so dead
        # branches drop out at -O1+; ensure unoptimized default/Debug builds link too.
        target_compile_options(${target} PRIVATE
            $<$<OR:$<CONFIG:>,$<CONFIG:Debug>>:-O1>)
        return()
    endif()
    set(blood ${LEVITATE_BLOOD_DIR})
    target_compile_definitions(${target} PRIVATE LEVITATE_BLOODLOSS)
    target_sources(${target} PRIVATE ${blood}/blood.cpp ${blood}/style.cpp ${blood}/blocks.cpp ${blood}/blocks.h ${ARGN})
    # The pages of the kit that this app has.
    get_target_property(sources ${target} SOURCES)
    foreach(page help firstrun releasepage install before firewall)
        if("../kit/${page}.cpp" IN_LIST sources)
            target_sources(${target} PRIVATE ${blood}/pages/${page}.cpp)
        endif()
    endforeach()
    file(GLOB files RELATIVE ${blood} CONFIGURE_DEPENDS ${blood}/art/*.png ${blood}/fonts/*.ttf)
    foreach(file ${files})
        set_source_files_properties(${blood}/${file} PROPERTIES QT_RESOURCE_ALIAS ${file})
        list(APPEND paths ${blood}/${file})
    endforeach()
    qt_add_resources(${target} blood PREFIX /blood FILES ${paths})
    # The licences of the letters.
    include(GNUInstallDirs)
    install(DIRECTORY ${blood}/fonts/ DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/desktop-apps
        FILES_MATCHING PATTERN "OFL-*.txt")
endfunction()
