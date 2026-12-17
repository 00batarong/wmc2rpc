cmake_minimum_required(VERSION 3.20)
project(wmc2rpc LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "wmc2rpc is a Windows-only application.")
endif()

add_executable(wmc2rpc WIN32
        src/main.cpp
        src/discord_rpc.cpp
        src/media_center.cpp
        src/tray_icon.cpp
)
target_compile_features(wmc2rpc PRIVATE cxx_std_20)
target_include_directories(wmc2rpc PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(wmc2rpc PRIVATE user32 shell32 ole32 oleaut32 uiautomationcore)
if(MINGW)
    target_link_options(wmc2rpc PRIVATE -municode)
endif()

include(CTest)
if(BUILD_TESTING)
    add_executable(media_center_protocol_tests
            tests/media_center_protocol_tests.cpp
            src/media_center.cpp
    )
    target_compile_features(media_center_protocol_tests PRIVATE cxx_std_20)
    target_include_directories(media_center_protocol_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(media_center_protocol_tests PRIVATE user32 ole32 oleaut32 uiautomationcore)
    add_test(NAME media_center_protocol_tests COMMAND media_center_protocol_tests)

    add_executable(media_center_activity_tests
            tests/media_center_activity_tests.cpp
            src/media_center.cpp
    )
    target_compile_features(media_center_activity_tests PRIVATE cxx_std_20)
    target_include_directories(media_center_activity_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
    target_link_libraries(media_center_activity_tests PRIVATE user32 ole32 oleaut32 uiautomationcore)
    add_test(NAME media_center_activity_tests COMMAND media_center_activity_tests)
endif()