cmake_minimum_required(VERSION 3.16)
project(cubecat VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network)

if(UNIX AND NOT APPLE)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    find_package(LayerShellQt QUIET)
endif()

# Xcode 26+ SDKs removed AGL.framework while Qt 6.8 CMake targets still reference it
if(APPLE)
    foreach(_qt_target IN ITEMS WrapOpenGL::WrapOpenGL Qt6::Gui Qt6::Widgets)
        if(TARGET "${_qt_target}")
            foreach(_prop IN ITEMS INTERFACE_LINK_LIBRARIES INTERFACE_LINK_OPTIONS)
                get_target_property(_qt_vals "${_qt_target}" "${_prop}")
                if(_qt_vals)
                    list(FILTER _qt_vals EXCLUDE REGEX "(^|[ /;-])AGL(\\.framework)?$")
                    set_target_properties("${_qt_target}" PROPERTIES "${_prop}" "${_qt_vals}")
                endif()
            endforeach()
        endif()
    endforeach()
endif()

set(CUBECAT_SOURCES
    src/CatEngine.cpp
    src/CatEngine.h
    src/CatOverlayWindow.cpp
    src/CatOverlayWindow.h
    src/CursorTracker.cpp
    src/CursorTracker.h
    src/main.cpp
    src/resources.qrc
)

if(WIN32)
    add_executable(cubecat WIN32 ${CUBECAT_SOURCES})
elseif(APPLE)
    add_executable(cubecat MACOSX_BUNDLE ${CUBECAT_SOURCES})
    set_target_properties(cubecat PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "CubeCat"
        MACOSX_BUNDLE_GUI_IDENTIFIER "dev.bluspx.cubecat"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    )
else()
    add_executable(cubecat ${CUBECAT_SOURCES})
endif()

target_link_libraries(cubecat PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Network
)

if(UNIX AND NOT APPLE)
    target_link_libraries(cubecat PRIVATE Qt6::DBus)
    if(LayerShellQt_FOUND)
        target_link_libraries(cubecat PRIVATE LayerShellQt::Interface)
        target_compile_definitions(cubecat PRIVATE HAVE_LAYER_SHELL_QT=1)
    endif()
endif()

include(GNUInstallDirs)
install(TARGETS cubecat
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
