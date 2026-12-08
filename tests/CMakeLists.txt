# Проверка тестовой среды. Не проверяет игровую функциональность.
add_executable(dummy_test dummy_test.cpp)
target_link_libraries(dummy_test PRIVATE GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(dummy_test PROPERTIES LABELS infrastructure)

#  тесты для сессии
add_executable(session_tests test_session.cpp)
target_link_libraries(session_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(session_tests)

add_executable(codec_tests test_codec.cpp)
target_link_libraries(codec_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(codec_tests)

add_executable(async_tests test_async.cpp)
target_link_libraries(async_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(async_tests)

add_executable(network_host_tests test_network_host.cpp)
target_link_libraries(network_host_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(network_host_tests)

add_executable(network_client_tests test_network_client.cpp)
target_link_libraries(network_client_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(network_client_tests)

add_executable(line_splitter_tests test_line_splitter.cpp)
target_link_libraries(line_splitter_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(line_splitter_tests)

# Тесты на настоящих сокетах: нужен свой main с QCoreApplication, поэтому GTest::gtest
add_executable(qt_net_tests test_qt_net.cpp)
target_link_libraries(qt_net_tests PRIVATE session_qt session core GTest::gtest)
add_test(NAME qt_net_tests COMMAND qt_net_tests)

add_executable(undo_restart_tests test_undo_restart.cpp)
target_link_libraries(undo_restart_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(undo_restart_tests)

add_executable(heartbeat_tests test_heartbeat.cpp)
target_link_libraries(heartbeat_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(heartbeat_tests)

add_executable(network_pause_tests test_network_pause.cpp)
target_link_libraries(network_pause_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(network_pause_tests)

add_executable(network_reconnect_tests test_network_reconnect.cpp)
target_link_libraries(network_reconnect_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(network_reconnect_tests)

add_executable(game_name_tests test_game_name.cpp)
target_link_libraries(game_name_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(game_name_tests)

add_executable(game_directory_tests test_game_directory.cpp)
target_link_libraries(game_directory_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(game_directory_tests)

add_executable(discovery_tests test_discovery.cpp)
target_link_libraries(discovery_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(discovery_tests)

add_executable(qt_lan_tests test_qt_lan.cpp)
target_link_libraries(qt_lan_tests PRIVATE session_qt session core GTest::gtest)
add_test(NAME qt_lan_tests COMMAND qt_lan_tests)


add_executable(qt_facades_tests test_qt_facades.cpp)


target_link_libraries(qt_facades_tests
    PRIVATE
        session_qt
        session
        core
        GTest::gtest
)

add_test(
    NAME qt_facades_tests
    COMMAND qt_facades_tests
)

# Тесты игрового ядра
add_executable(core_tests core_Tests.cpp)
target_link_libraries(core_tests PRIVATE core GTest::gtest_main)
gtest_discover_tests(core_tests)
add_executable(ai_tests test_ai.cpp)
target_link_libraries(ai_tests PRIVATE session GTest::gtest_main)
gtest_discover_tests(ai_tests)

get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
foreach(target IN ITEMS qt_net_tests qt_lan_tests qt_facades_tests)
    set_tests_properties(${target} PROPERTIES
        TIMEOUT 65
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${compiler_bin};PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
endforeach()

add_subdirectory(gui_session)
set_tests_properties(qt_lan_tests qt_facades_tests PROPERTIES RESOURCE_LOCK tictactoe_lan)

add_executable(session_integration_tests test_session_integration.cpp)
target_link_libraries(session_integration_tests PRIVATE session core GTest::gtest_main)
gtest_discover_tests(session_integration_tests)


# Тесты асинхронных игроков
add_executable(async_player_tests test_async_player.cpp)

target_link_libraries(async_player_tests
    PRIVATE
        session_qt
        session
        core
        GTest::gtest
)

add_test(
    NAME async_player_tests
    COMMAND async_player_tests
)

set_tests_properties(async_player_tests PROPERTIES
    TIMEOUT 30
    ENVIRONMENT_MODIFICATION
    "PATH=path_list_prepend:${compiler_bin};PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
)
