cmake_minimum_required(VERSION 3.28)

project(reversepoll_obs VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Widgets WebSockets)
find_package(libobs REQUIRED)
find_package(obs-frontend-api REQUIRED)

add_library(reversepoll_obs MODULE
    data/reactions.qrc
    src/plugin-main.cpp
    src/reversepoll-api.cpp
    src/reversepoll-api.hpp
    src/reversepoll-state.cpp
    src/reversepoll-state.hpp
    src/reversepoll-dock.cpp
    src/reversepoll-dock.hpp
    src/reversepoll-settings.cpp
    src/reversepoll-overlay.cpp
    src/reversepoll-overlay.hpp
    src/reversepoll-render.cpp
)

target_link_libraries(reversepoll_obs PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::WebSockets
    Qt6::Widgets
    OBS::libobs
    OBS::obs-frontend-api
)

target_compile_definitions(reversepoll_obs PRIVATE QT_NO_KEYWORDS)

if (WIN32)
    target_link_libraries(reversepoll_obs PRIVATE Advapi32 User32)
    set_target_properties(reversepoll_obs PROPERTIES PREFIX "" SUFFIX ".dll")
endif()

if (UNIX AND NOT APPLE)
    set_target_properties(reversepoll_obs PROPERTIES PREFIX "")
    install(TARGETS reversepoll_obs LIBRARY DESTINATION reversepoll_obs/bin/64bit)
    install(DIRECTORY data/ DESTINATION reversepoll_obs/data)
else()
    install(TARGETS reversepoll_obs LIBRARY DESTINATION obs-plugins/reversepoll_obs/bin)
    install(DIRECTORY data/ DESTINATION obs-plugins/reversepoll_obs/data)
endif()

add_executable(reversepoll_preview
    data/reactions.qrc
    src/preview-main.cpp
    src/reversepoll-api.cpp
    src/reversepoll-state.cpp
    src/reversepoll-dock.cpp
    src/reversepoll-settings.cpp
    src/reversepoll-render.cpp
)
target_compile_definitions(reversepoll_preview PRIVATE QT_NO_KEYWORDS)
target_link_libraries(reversepoll_preview PRIVATE Qt6::Widgets Qt6::Network Qt6::WebSockets)
if (WIN32)
    target_link_libraries(reversepoll_preview PRIVATE Advapi32 User32)
endif()
enable_testing()
add_test(NAME overlay-alpha COMMAND reversepoll_preview --self-test)
set_tests_properties(overlay-alpha PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
add_test(NAME settings-ui COMMAND reversepoll_preview --settings-test)
set_tests_properties(settings-ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(reversepoll_api_test src/api-test.cpp src/reversepoll-api.cpp)
target_compile_definitions(reversepoll_api_test PRIVATE QT_NO_KEYWORDS)
target_link_libraries(reversepoll_api_test PRIVATE Qt6::Core Qt6::Network Qt6::WebSockets)
add_test(NAME api-client COMMAND reversepoll_api_test)
add_executable(reversepoll_overlay_test
    data/reactions.qrc
    src/overlay-test.cpp
    src/reversepoll-overlay.cpp
    src/reversepoll-render.cpp
    src/reversepoll-state.cpp
    src/reversepoll-api.cpp
)
target_compile_definitions(reversepoll_overlay_test PRIVATE QT_NO_KEYWORDS)
target_link_libraries(reversepoll_overlay_test PRIVATE Qt6::Widgets Qt6::Network Qt6::WebSockets OBS::libobs)
add_test(NAME overlay-contract COMMAND reversepoll_overlay_test)
set_tests_properties(overlay-contract PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
