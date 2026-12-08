function(add_gui_test name source)
    qt_add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE tictactoe_ui Qt6::Test)
    if(MSVC)
        target_compile_options(${name} PRIVATE /utf-8)
    endif()
    get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    foreach(scenario IN LISTS ARGN)
        set(test_name "${name}.${scenario}")
        add_test(NAME "${test_name}" COMMAND ${name} "${scenario}")
        set_tests_properties("${test_name}" PROPERTIES
            TIMEOUT 75 LABELS gui
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${compiler_bin};PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
        if(name STREQUAL "NetworkGuiIntegration")
            set_tests_properties("${test_name}" PROPERTIES
                LABELS "gui;network" RESOURCE_LOCK tictactoe_lan)
        endif()
    endforeach()
endfunction()

add_gui_test(GuiIntegration gui_session_test.cpp
    sizeBoundariesAndWinLength
    arrowKeysEnterAndSpaceChangeBoard
    continueRestoresLocalBoardTurnAndUndo
    restoresBotModeAndDifficulty
    rejectsCorruptLocalHistory
    botSideRoundTrip
    migratesVersionOneBotSaveOnFourByFour
    singleSizeStartsSessionAndClickMakesMove
    botModeUpdatesBoardFromSession
    undoAndRestartButtonsUpdateBoard
    winnerFromTeamRulesIsDisplayed
    drawFromTeamRulesIsDisplayed
    networkMoveAndRemoteReplyReachGui
    networkRefusalIsDisplayed
)

add_gui_test(NetworkGuiIntegration network_gui_test.cpp
    joinsGameFoundThroughLanCatalog
    choosesSideAndPlaysWithAgreedUndoAndRestart
    cannotJoinGameAlreadyHostedInSameWindow
    showsCountdownAndAutomaticallyResumesAfterSocketLoss
    disablesRestartAfterDisconnectAtEndOfGame
    fourByFourNetworkGameEndsOnlyOnFourthMark
    reportsWelcomeTimeout
    hostRejectsConnectionWithoutHelloAndCanStillPlay
)
