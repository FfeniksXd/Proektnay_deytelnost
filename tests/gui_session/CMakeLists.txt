function(add_gui_test name source library)
    qt_add_executable(${name} ${source})
    set_target_properties(${name} PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(${name} PRIVATE ${library} Qt6::Test)
    if(MSVC)
        target_compile_options(${name} PRIVATE /utf-8)
    endif()
    get_filename_component(compiler_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
    set(labels "gui;gui-integration")
    if(name STREQUAL "GuiUnit")
        set(labels "gui;gui-unit")
    elseif(name STREQUAL "NetworkGuiIntegration")
        list(APPEND labels network)
    endif()
    foreach(scenario IN LISTS ARGN)
        set(test_name "${name}.${scenario}")
        add_test(NAME "${test_name}" COMMAND ${name} "${scenario}")
        set_tests_properties("${test_name}" PROPERTIES
            TIMEOUT 75 LABELS "${labels}"
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
            ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${compiler_bin};PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>")
        if(name STREQUAL "NetworkGuiIntegration")
            set_tests_properties("${test_name}" PROPERTIES
                RESOURCE_LOCK tictactoe_lan)
        endif()
    endforeach()
endfunction()

if(TARGET tictactoe_ui)
    add_gui_test(GuiIntegration gui_session_test.cpp tictactoe_ui
        sizeBoundariesAndWinLength
        arrowKeysEnterAndSpaceChangeBoard
        continueRestoresLocalBoardTurnAndUndo
        restoresBotModeAndDifficulty
        rejectsCorruptLocalHistory
        botSideRoundTrip
        continuesWhenSavedTurnBelongsToBot
        migratesVersionOneBotSaveOnFourByFour
        singleSizeStartsSessionAndClickMakesMove
        botModeUpdatesBoardFromSession
        undoAndRestartButtonsUpdateBoard
        winnerFromTeamRulesIsDisplayed
        drawFromTeamRulesIsDisplayed
        networkMoveAndRemoteReplyReachGui
        networkRefusalIsDisplayed
    )

    add_gui_test(NetworkGuiIntegration network_gui_test.cpp tictactoe_ui
        joinsGameFoundThroughLanCatalog
        choosesSideAndPlaysWithAgreedUndoAndRestart
        cannotJoinGameAlreadyHostedInSameWindow
        showsCountdownAndAutomaticallyResumesAfterSocketLoss
        disablesRestartAfterDisconnectAtEndOfGame
        fourByFourNetworkGameEndsOnlyOnFourthMark
        reportsWelcomeTimeout
        hostRejectsConnectionWithoutHelloAndCanStillPlay
    )
endif()

add_gui_test(GuiUnit gui_unit_test.cpp tictactoe_gui
    menuAndSizeValidation
    botSettingsAndScriptedTurn
    mouseKeyboardAndRejectedMove
    failedLocalCreation
    victoryAndDraw
    undoRestartAndSave
    restoresSettingsAndRejectsBadSave
    hostSettingsAndListeningError
    joinAndConnectionEvents
    lanCatalogSelection
    networkConsentAndMalformedBoard
)
