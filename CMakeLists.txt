cmake_minimum_required(VERSION 3.16)
project(RocketLeagueRGB VERSION 0.3.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)

# The plugin has to use the same Qt as OpenRGB: Qt 6, like OpenRGB 1.1's builds.
set(OPENRGB_DIR "" CACHE PATH "OpenRGB source tree matching the installed OpenRGB")
option(RLRGB_TESTS "Build the tests" ON)

# Only Qt parts every OpenRGB ships: its Windows build leaves out Qt Network.
find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wno-unused-parameter)
elseif(MSVC)
    add_compile_options(/utf-8 /W3)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()

# Everything that does not need OpenRGB: tested on its own.
add_library(rlcore STATIC
    src/core/App.cpp
    src/core/Effects.cpp
    src/core/Engine.cpp
    src/core/GameSetup.cpp
    src/core/Layout.cpp
    src/core/Player.cpp
    src/core/Settings.cpp
    src/core/StatsClient.cpp
    src/core/TcpSocket.cpp
)
target_include_directories(rlcore PUBLIC src/core)
target_link_libraries(rlcore PUBLIC Qt6::Core)
if(WIN32)
    target_link_libraries(rlcore PUBLIC ws2_32)
endif()

if(OPENRGB_DIR)
    if(NOT EXISTS "${OPENRGB_DIR}/OpenRGBPluginInterface.h")
        message(FATAL_ERROR "OPENRGB_DIR has no OpenRGBPluginInterface.h: ${OPENRGB_DIR}")
    endif()
    add_library(RocketLeagueRGB MODULE
        src/plugin/KeyboardView.cpp
        src/plugin/OpenRGBDevice.cpp
        src/plugin/RocketLeagueTab.cpp
        src/plugin/RocketLeaguePlugin.cpp
    )
    set_target_properties(RocketLeagueRGB PROPERTIES PREFIX "lib")
    # Metadata OpenRGB reads before loading a plugin (API version, ID, name).
    configure_file(src/plugin/RocketLeagueRGB.json.in
        "${CMAKE_CURRENT_BINARY_DIR}/plugin_meta/RocketLeagueRGB.json" @ONLY)
    set_property(TARGET RocketLeagueRGB APPEND PROPERTY AUTOMOC_DEPEND_FILTERS
        "Q_PLUGIN_METADATA" "FILE \"([^\"]+)\"")
    target_include_directories(RocketLeagueRGB PRIVATE
        "${CMAKE_CURRENT_BINARY_DIR}/plugin_meta"
        src/plugin
        "${OPENRGB_DIR}"
        "${OPENRGB_DIR}/i2c_smbus"
        "${OPENRGB_DIR}/RGBController"
        "${OPENRGB_DIR}/dependencies/json"
    )
    target_compile_definitions(RocketLeagueRGB PRIVATE RLRGB_VERSION="${PROJECT_VERSION}")
    target_link_libraries(RocketLeagueRGB PRIVATE rlcore Qt6::Widgets)
    # cmake --install build --prefix ~/.config/OpenRGB/plugins
    install(TARGETS RocketLeagueRGB LIBRARY DESTINATION .)
else()
    message(STATUS "OPENRGB_DIR not set: building only the core and its tests")
endif()

if(RLRGB_TESTS)
    enable_testing()
    # Tests may use Qt Network for their fake game servers.
    find_package(Qt6 REQUIRED COMPONENTS Test Network)
    foreach(name engine player stats setup app)
        add_executable(test_${name} tests/test_${name}.cpp tests/helpers.cpp)
        target_include_directories(test_${name} PRIVATE tests)
        target_link_libraries(test_${name} PRIVATE rlcore Qt6::Test Qt6::Network)
        target_compile_definitions(test_${name} PRIVATE
            RLRGB_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
        add_test(NAME ${name} COMMAND test_${name})
        set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endforeach()
    if(OPENRGB_DIR)
        # The built plugin, loaded like OpenRGB does, with a fake keyboard and game.
        add_executable(plugin_host tests/plugin_host.cpp
            "${OPENRGB_DIR}/RGBController/RGBController.cpp")
        target_include_directories(plugin_host PRIVATE
            "${OPENRGB_DIR}" "${OPENRGB_DIR}/i2c_smbus" "${OPENRGB_DIR}/RGBController"
            "${OPENRGB_DIR}/dependencies/json")
        find_package(Threads REQUIRED)
        target_link_libraries(plugin_host PRIVATE Threads::Threads)
        target_link_libraries(plugin_host PRIVATE Qt6::Widgets Qt6::Network
            Qt6::Test)
        target_compile_definitions(plugin_host PRIVATE
            RLRGB_TEST_DATA="${CMAKE_CURRENT_SOURCE_DIR}/tests/data")
        add_test(NAME plugin COMMAND plugin_host $<TARGET_FILE:RocketLeagueRGB>
            "${CMAKE_CURRENT_BINARY_DIR}/pictures")
        set_tests_properties(plugin PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()
