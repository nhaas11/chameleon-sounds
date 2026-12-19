cmake_minimum_required(VERSION 3.20)
project(chameleon-sounds VERSION 0.1.1 LANGUAGES CXX)

set(QT_MIN_VERSION 6.5)
set(KF_MIN_VERSION 6.0)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ECM ${KF_MIN_VERSION} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)

find_package(Qt6 ${QT_MIN_VERSION} REQUIRED COMPONENTS Core Concurrent DBus Gui Multimedia Qml Quick QuickControls2 Sql Widgets)
find_package(KF6 ${KF_MIN_VERSION} REQUIRED COMPONENTS Kirigami KIO)
find_package(PkgConfig REQUIRED)
pkg_check_modules(TAGLIB REQUIRED IMPORTED_TARGET taglib)

# Reading sound files' metadata and the library index, without any windows: shared with the tests
add_library(chameleon-sounds-core STATIC src/metadata.cpp src/library.cpp src/peaks.cpp)
target_include_directories(chameleon-sounds-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(chameleon-sounds-core PUBLIC Qt6::Core Qt6::Concurrent Qt6::Sql Qt6::Multimedia PkgConfig::TAGLIB)

add_executable(chameleon-sounds
    src/main.cpp src/soundmodel.cpp src/waveform.cpp src/player.cpp src/mpris.cpp src/app.cpp)
qt_policy(SET QTP0001 NEW)     # the QML module under qrc:/qt/qml, where the engine looks
qt_add_qml_module(chameleon-sounds
    URI tech.gumshoe.sounds
    VERSION 1.0
    NO_PLUGIN
    QML_FILES
        qml/Main.qml
        qml/SoundRow.qml
        qml/PlayerBar.qml
        qml/SettingsPage.qml
        qml/DetailsDialog.qml
)
target_compile_definitions(chameleon-sounds PRIVATE CHAMELEON_SOUNDS_VERSION="${PROJECT_VERSION}")
target_link_libraries(chameleon-sounds PRIVATE chameleon-sounds-core
    Qt6::DBus Qt6::Gui Qt6::Multimedia Qt6::Qml Qt6::Quick Qt6::QuickControls2 Qt6::Widgets KF6::KIOGui)

install(TARGETS chameleon-sounds ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES chameleon-sounds.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES tech.gumshoe.ChameleonSounds.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES chameleon-sounds.svg DESTINATION ${KDE_INSTALL_FULL_ICONDIR}/hicolor/scalable/apps)

if(BUILD_TESTING)
    add_executable(test-metadata tests/test_metadata.cpp)
    target_link_libraries(test-metadata PRIVATE chameleon-sounds-core)
    add_test(NAME metadata COMMAND test-metadata)
endif()
