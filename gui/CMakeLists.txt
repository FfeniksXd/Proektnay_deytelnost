qt_add_library(tictactoe_ui STATIC
    gamewindow.cpp gamewindow.h
    gameboard.cpp gameboard.h
    localgame.cpp localgame.h
    networkdialog.cpp networkdialog.h
    sessionbinding.cpp sessionbinding.h
)
target_include_directories(tictactoe_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(tictactoe_ui PUBLIC Qt6::Widgets session_qt)

qt_add_executable(app main.cpp)
target_compile_definitions(app PRIVATE TICTACTOE_WITH_SESSION)
target_link_libraries(app PRIVATE tictactoe_ui)

if(MSVC)
    target_compile_options(tictactoe_ui PRIVATE /utf-8)
endif()
