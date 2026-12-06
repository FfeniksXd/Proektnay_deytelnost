qt_add_executable(app
    main.cpp
    gamewindow.cpp
    gamewindow.h
    gameboard.cpp
    gameboard.h
)

target_link_libraries(app PRIVATE Qt6::Widgets session core)

if(TARGET session_qt)
    target_sources(app PRIVATE sessionbinding.cpp sessionbinding.h networkdialog.cpp networkdialog.h)
    target_compile_definitions(app PRIVATE TICTACTOE_WITH_SESSION)
    target_link_libraries(app PRIVATE session_qt)
endif()

if(MSVC)
    target_compile_options(app PRIVATE /utf-8)
endif()
