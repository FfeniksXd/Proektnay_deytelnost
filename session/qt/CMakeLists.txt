
add_library(session_qt STATIC)

target_sources(session_qt PRIVATE
    QtTcpConnection.cpp
    QtScheduler.cpp
    QtHostServer.cpp
    QtLanAnnouncer.cpp
    QtLanBrowser.cpp

    HostedGame.cpp
    JoinedGame.cpp
    LanGameCatalog.h

    AsyncPlayer.h
    AsyncPlayer.cpp
)

target_link_libraries(session_qt
    PUBLIC session Qt6::Network
)

target_include_directories(session_qt
    PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
)
