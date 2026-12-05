#include "JoinedGame.h"
#include <QTimer>
#include <algorithm>
#include <utility>

JoinedGame::JoinedGame(NetTiming timing)
    : client_(&scheduler_, timing) {
    client_.setConnectionFactory([this]() -> IConnection* {
        return createConnection();
    });
}

JoinedGame::~JoinedGame() {
    client_.setObserver(nullptr);
    client_.disconnect();
}

IGameController* JoinedGame::controller() {
    return &client_;
}

bool JoinedGame::connectToHost(const QString& address, quint16 port) {
    if (client_.state() != NetworkClient::State::Idle) return false;
    if (address.trimmed().isEmpty() || port == 0) return false;

    address_ = address.trimmed();
    port_ = port;

    QtTcpConnection* connection = createConnection();
    client_.connect(*connection);
    return true;
}

bool JoinedGame::connectToGame(const FoundGame& game) {
    if (!game.open || game.port < 1 || game.port > 65535) return false;

    return connectToHost(QString::fromStdString(game.address),
                         static_cast<quint16>(game.port));
}

void JoinedGame::disconnect() {
    client_.disconnect();
}

// Создаём новое соединение для первого подключения или возвращения в партию.
// QtTcpConnection сам откладывает подключение, поэтому клиент успеет выставить обработчики.
QtTcpConnection* JoinedGame::createConnection() {
    auto connection = std::make_unique<QtTcpConnection>();
    connection->setOnFinished([this](QtTcpConnection* c) { retire(c); });

    QtTcpConnection* raw = connection.get();
    connections_.push_back(std::move(connection));
    raw->connectToHost(address_, port_);
    return raw;
}

// Соединение завершилось: удаляем его на следующем витке цикла событий,
// чтобы не уничтожить объект внутри его собственного обработчика.
void JoinedGame::retire(QtTcpConnection* connection) {
    auto it = std::find_if(connections_.begin(), connections_.end(),
                           [connection](const std::unique_ptr<QtTcpConnection>& p) {
                               return p.get() == connection;
                           });
    if (it == connections_.end()) return;

    graveyard_.push_back(std::move(*it));
    connections_.erase(it);
    QTimer::singleShot(0, &context_, [this] { graveyard_.clear(); });
}