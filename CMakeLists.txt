cmake_minimum_required(VERSION 3.21)
project(smooth-sticky-notes VERSION 0.1.0 LANGUAGES CXX)

# Tests need Qt Test and run against the build; packages turn them off
option(BUILD_TESTING "Build the tests" ON)

include(GNUInstallDirs)
# Plasma finds QML modules here (the distribution's Qt QML directory)
set(QML_INSTALL_DIR "${CMAKE_INSTALL_LIBDIR}/qt6/qml" CACHE PATH "Where the StickyNotes.Core QML module is installed")

add_subdirectory(native)

# The widget itself: a Plasma package, installed as it is
install(DIRECTORY applet/ DESTINATION ${CMAKE_INSTALL_DATADIR}/plasma/plasmoids/stickynotes.note)
