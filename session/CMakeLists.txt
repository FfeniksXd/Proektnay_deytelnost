add_library(session STATIC)

# Все .cpp этой папки. Новый файл нужно добавлять сюда: иначе он не скомпилируется
# и при сборке появятся ошибки "undefined reference".
target_sources(session PRIVATE
    # партия и игроки
    GameSession.cpp
    RemotePlayer.cpp
    AIUtils.cpp
    EasyAI.cpp
    MediumAI.cpp
    HardAI.cpp
    AIFactory.cpp
    # протокол
    Codec.cpp
    LineSplitter.cpp
    # сеть: хост, клиент, проверка живости
    Heartbeat.cpp
    NetworkHost.cpp
    NetworkClient.cpp
    # поиск игр в локальной сети
    GameName.cpp
    Discovery.cpp
    GameDirectory.cpp
)

# Сессия зависит от модуля core; JSON нужен только внутри session (кодеки)
target_link_libraries(session PUBLIC core PRIVATE nlohmann_json::nlohmann_json)
target_include_directories(session PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# Адаптеры Qt (отдельная библиотека session_qt)
add_subdirectory(qt)