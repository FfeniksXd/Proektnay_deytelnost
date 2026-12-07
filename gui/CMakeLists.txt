qt_add_library(tictactoe_gui STATIC
    gamewindow.cpp gamewindow.h
    gameboard.cpp gameboard.h
    localgame.cpp localgame.h
    networkdialog.cpp networkdialog.h
    sessionbinding.cpp sessionbinding.h
    guibackend.h winlength.h
)
target_include_directories(tictactoe_gui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${PROJECT_SOURCE_DIR}/core
    ${PROJECT_SOURCE_DIR}/session
)
target_link_libraries(tictactoe_gui PUBLIC Qt6::Widgets Qt6::Network)

if(MSVC)
    target_compile_options(tictactoe_gui PRIVATE /utf-8)
endif()

if(TICTACTOE_GUI_ONLY)
    # Board is the value passed by IGameObserver. The standalone build does not
    # configure the rules, AI, session, TCP, or discovery implementations.
    target_sources(tictactoe_gui PRIVATE ${PROJECT_SOURCE_DIR}/core/Board.cpp)
else()
    target_link_libraries(tictactoe_gui PUBLIC core)
    qt_add_library(tictactoe_ui STATIC guibackend.cpp)
    target_link_libraries(tictactoe_ui PUBLIC tictactoe_gui session_qt)

    qt_add_executable(app main.cpp)
    target_compile_definitions(app PRIVATE TICTACTOE_WITH_SESSION)
    target_link_libraries(app PRIVATE tictactoe_ui)
endif()
