#pragma once
#include "Codec.h"
#include "Heartbeat.h"
#include "IConnection.h"
#include "IGameController.h"
#include "IGameObserver.h"
#include "IScheduler.h"
#include "NetTiming.h"
#include <functional>
#include <memory>
#include <optional>
#include <string>

// Создаёт НОВОЕ соединение с хостом и сразу начинает подключаться (для возвращения в партию).
// События соединения должны приходить асинхронно, не внутри этого вызова. Соединением владеет
// тот, кто вызвал фабрику (адаптер Qt): клиент только закрывает его и больше не трогает.
using ConnectionFactory = std::function<IConnection*()>;

// Сторона клиента сетевой игры. Для окна выглядит как IGameController (как GameSession
// и NetworkHost), но настоящей партии не ведёт: правила применяет хост, а клиент
// хранит копию состояния, которую хост присылает (docs/PROTOCOL.md).
//
// Свой ход клиент НЕ ставит на доску сам: он отправляет его хосту и ждёт move_applied.
// Пока ответ не пришёл, повторные ходы не принимаются (makeHumanMove вернёт false).
//
// Состояния: Idle -> Connecting (отправили hello) -> Playing (пришёл welcome) -> Finished
// (партия окончена, прервана или соединение потеряно).
//
// Соединением клиент НЕ владеет (его создаёт адаптер Qt): оно должно жить, пока не сработал
// onClosed или пока клиент не вызвал close().
//
// Реализовано: подключение, ходы, конец игры, sync, отмена хода и перезапуск партии с
// согласием соперника. Если задан планировщик: ping, таймаут подключения. Если задана ещё и
// фабрика соединений: при потере связи клиент не прерывает партию, а раз в секунду пробует
// вернуться по токену (Reconnecting), пока не истечёт время паузы хоста.
class NetworkClient : public IGameController {
public:
    // Reconnecting: связь с хостом потеряна, пробуем вернуться (только с планировщиком и фабрикой)
    enum class State { Idle, Connecting, Playing, Reconnecting, Finished };

    // scheduler == nullptr: без таймеров (ping, таймаут подключения и возвращение не работают;
    // потеря связи сразу завершает партию). Планировщик должен жить дольше клиента.
    explicit NetworkClient(IScheduler* scheduler = nullptr, NetTiming timing = {});
    ~NetworkClient() override;
    NetworkClient(const NetworkClient&) = delete;
    NetworkClient& operator=(const NetworkClient&) = delete;

    // Начать подключение (отправляет hello). Партия начнётся, когда придёт welcome.
    void connect(IConnection& connection);
    // Откуда брать новые соединения для возвращения в партию (без фабрики не возвращаемся)
    void setConnectionFactory(ConnectionFactory factory);
    // Аккуратный выход (отправляет bye и закрывает соединение). Окну событий не шлёт.
    void disconnect();

    State state() const;
    Cell mySymbol() const;   // осмысленно после welcome

    // --- IGameController ---
    void setObserver(IGameObserver* observer) override;
    void start() override;                       // партия начнётся, когда хост пришлёт welcome
    bool makeHumanMove(Position p) override;     // true = ход отправлен хосту
    void requestUndo() override;                 // отменить мой последний ход (нужно согласие хоста)
    void respondToUndo(bool accept) override;    // ответ на запрос отмены от хоста
    void requestRestart() override;              // начать заново (нужно согласие хоста)
    void respondToRestart(bool accept) override; // ответ на запрос перезапуска от хоста
    const Board& board() const override;
    Cell currentPlayer() const override;
    bool isGameOver() const override;
    std::optional<Cell> winner() const override;

private:
    void onLine(const std::string& line);
    void onClosed();
    void handle(const proto::Message& message);

    void onWelcome(const proto::Welcome& m);
    void onMoveApplied(const proto::MoveApplied& m);
    void onMoveRejected(const proto::MoveRejected& m);
    void onGameOver(const proto::GameOver& m);
    void onSync(const proto::Sync& m);
    void onUndoRequest(int moveNo);
    void onUndoApplied();
    void onUndoDeclined();
    void onRestartRequest();
    void onRestartApplied(const proto::RestartApplied& m);
    void onRestartDeclined();
    bool canRestart() const;

    // --- Ping, возвращение, таймеры ---
    void attach(IConnection* connection);
    void startHeartbeat();
    void stopHeartbeat();
    void onSilence();
    void connectionLost();
    void startReconnecting();
    void attemptReconnect();
    void abandonAttempt();
    void scheduleRetry();
    void resumeAfterReconnect(const proto::Welcome& m);
    void giveUp(const std::string& reason);
    void cancelAttemptTimer();
    void cancelTimers();

    void send(const proto::Message& message);
    void closeConnection();
    void fail(const std::string& code, const std::string& text);   // фатальная ошибка
    void unexpected(const std::string& text);                      // нефатальная

    IConnection* conn_ = nullptr;
    IGameObserver* gui_ = nullptr;

    State state_ = State::Idle;
    GameMode mode_{};
    Board board_;
    Cell mySymbol_ = Cell::X;
    Cell currentPlayer_ = Cell::X;
    bool gameOver_ = false;
    std::optional<Cell> winner_;
    int moveCount_ = 0;
    std::string token_;           // понадобится для переподключения (часть Б)
    bool pendingMove_ = false;    // свой ход отправлен, подтверждения ещё нет
    bool errorReceived_ = false;  // хост уже объяснил причину отказа сообщением error

    // Запрос отмены или перезапуска, который ждёт ответа (одновременно не больше одного).
    // Пока он ждёт, свои ходы не принимаются.
    enum class Request { None, UndoByMe, UndoFromHost, RestartByMe, RestartFromHost };
    Request req_ = Request::None;
    int reqMoveNo_ = 0;

    // Таймеры (только если задан планировщик)
    IScheduler* scheduler_ = nullptr;
    NetTiming timing_;
    ConnectionFactory factory_;
    std::unique_ptr<Heartbeat> heartbeat_;
    TimerId connectTimer_ = 0;     // таймаут подключения (первого или одной попытки возвращения)
    TimerId reconnectTimer_ = 0;   // общий срок на возвращение
    TimerId retryTimer_ = 0;       // пауза до следующей попытки
};