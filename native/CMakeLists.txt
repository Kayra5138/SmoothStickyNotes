cmake_minimum_required(VERSION 3.21)
project(stickynotes_native LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Qml Quick)
# notes kept on top live in the shell's top layer
find_package(LayerShellQt REQUIRED)
qt_standard_project_setup(REQUIRES 6.5)
# test programs land in the top of the build tree (scripts and docs use build/tst_*)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})

set(BACKEND_SOURCES
    src/frontmatter.h src/frontmatter.cpp
    src/notefile.h src/notefile.cpp
    src/notestore.h src/notestore.cpp
    src/notelistmodel.h src/notelistmodel.cpp
    src/vault.h src/vault.cpp
    src/recorder.h src/recorder.cpp
    src/audioplayer.h src/audioplayer.cpp
    src/mdline.h src/mdline.cpp
    src/noteeditor.h src/noteeditor.cpp
    src/placement.h src/placement.cpp
    src/drawing.h src/drawing.cpp
)

# --- QML plugin: import StickyNotes.Core -------------------------------------
# Kept small (Qt Core, plus Gui/Quick for the editor coloring and the
# clipboard): it runs inside plasmashell. Sound is recorded and played by
# separate processes (pw-record, ffmpeg + pw-play), never in here.
qt_add_qml_module(stickynotes_core
    URI StickyNotes.Core
    VERSION 1.0
    PLUGIN_TARGET stickynotes_core
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/StickyNotes/Core
    SOURCES ${BACKEND_SOURCES}
)
target_include_directories(stickynotes_core PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(stickynotes_core PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick LayerShellQt::Interface)

if(NOT QML_INSTALL_DIR)
    set(QML_INSTALL_DIR "lib/qt6/qml")
endif()
install(TARGETS stickynotes_core LIBRARY DESTINATION ${QML_INSTALL_DIR}/StickyNotes/Core)
install(FILES
    ${CMAKE_BINARY_DIR}/qml/StickyNotes/Core/qmldir
    ${CMAKE_BINARY_DIR}/qml/StickyNotes/Core/stickynotes_core.qmltypes
    DESTINATION ${QML_INSTALL_DIR}/StickyNotes/Core)

# --- Tests -------------------------------------------------------------------
if(NOT BUILD_TESTING)
    return()
endif()
find_package(Qt6 REQUIRED COMPONENTS Test GuiPrivate)
enable_testing()
qt_add_executable(tst_notefile tests/tst_notefile.cpp ${BACKEND_SOURCES})
target_include_directories(tst_notefile PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(tst_notefile PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test LayerShellQt::Interface)
add_test(NAME tst_notefile COMMAND tst_notefile)

qt_add_executable(tst_mdline tests/tst_mdline.cpp src/mdline.h src/mdline.cpp)
target_include_directories(tst_mdline PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(tst_mdline PRIVATE Qt6::Core Qt6::Test)
add_test(NAME tst_mdline COMMAND tst_mdline)

qt_add_executable(tst_noteeditor tests/tst_noteeditor.cpp ${BACKEND_SOURCES})
target_include_directories(tst_noteeditor PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(tst_noteeditor PRIVATE Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Test LayerShellQt::Interface)
add_test(NAME tst_noteeditor COMMAND tst_noteeditor)

qt_add_executable(tst_drawing tests/tst_drawing.cpp ${BACKEND_SOURCES})
target_include_directories(tst_drawing PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
# (GuiPrivate: a stylus's events, sent the way the platform sends them)
target_link_libraries(tst_drawing PRIVATE Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Qml Qt6::Quick Qt6::Test LayerShellQt::Interface)
add_test(NAME tst_drawing COMMAND tst_drawing)
