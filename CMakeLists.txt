cmake_minimum_required(VERSION 3.19)
project(winfile-qt VERSION 1.9.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)
find_package(KF6Purpose REQUIRED)  # "Compartilhar como" (o mesmo menu do Dolphin)

add_executable(winfile-qt
    src/main.cpp
    src/theme.cpp
    src/bitmaps.cpp
    src/modicons.cpp
    src/drives.cpp
    src/fsutil.cpp
    src/dlgloader.cpp
    src/treepane.cpp
    src/dirpane.cpp
    src/dirwindow.cpp
    src/drivebar.cpp
    src/toolbar.cpp
    src/statusbar.cpp
    src/fileops.cpp
    src/dialogs.cpp
    src/mainwindow.cpp
    res/winfile.qrc
)

target_compile_definitions(winfile-qt PRIVATE WINFILE_VERSION="${PROJECT_VERSION}")
target_link_libraries(winfile-qt PRIVATE Qt6::Widgets KF6::Purpose KF6::PurposeWidgets)

include(GNUInstallDirs)
install(TARGETS winfile-qt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES packaging/winfile-qt.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES res/ico/winfile256.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME winfile-qt.png)
install(FILES res/ico/winfile48.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/48x48/apps RENAME winfile-qt.png)
install(FILES res/ico/winfile32.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/32x32/apps RENAME winfile-qt.png)
install(FILES res/ico/winfile16.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/16x16/apps RENAME winfile-qt.png)

option(WINFILE_TESTS "Compilar os testes" ON)
if(WINFILE_TESTS)
    add_executable(test_fileops tests/test_fileops.cpp src/fileops.cpp src/fsutil.cpp src/dlgloader.cpp
        src/bitmaps.cpp src/theme.cpp res/winfile.qrc)
    target_compile_definitions(test_fileops PRIVATE WINFILE_VERSION="${PROJECT_VERSION}")
    target_link_libraries(test_fileops PRIVATE Qt6::Widgets)

    find_package(Qt6 COMPONENTS Test)
    if(Qt6Test_FOUND)
        set(WINFILE_UI_SOURCES src/theme.cpp src/bitmaps.cpp src/modicons.cpp src/drives.cpp src/fsutil.cpp src/dlgloader.cpp
            src/treepane.cpp src/dirpane.cpp src/dirwindow.cpp src/drivebar.cpp src/toolbar.cpp src/statusbar.cpp
            src/fileops.cpp src/dialogs.cpp src/mainwindow.cpp res/winfile.qrc)
        add_executable(test_ui tests/test_ui.cpp ${WINFILE_UI_SOURCES})
        target_compile_definitions(test_ui PRIVATE WINFILE_VERSION="${PROJECT_VERSION}")
        target_link_libraries(test_ui PRIVATE Qt6::Widgets Qt6::Test KF6::Purpose KF6::PurposeWidgets)
    endif()
endif()
