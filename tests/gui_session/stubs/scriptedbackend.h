#pragma once

#include "guibackend.h"
#include "NetworkHost.h"

// An observer driver and request recorder. Tests decide exactly which events
// are delivered. The double does not choose moves or decide game outcomes.
class ScriptedSession final : public GuiSession, public IGameController {
public:
    explicit ScriptedSession(int size = 3, quint16 port = 0) : position(size), port(port) {}

    IGameController& controller() override { return *this; }
    quint16 listeningPort() const override { return port; }
    void resume() override { resumed = true; }
    void setObserver(IGameObserver* value) override { observer = value; }
    void start() override {
        ++starts;
        observer->onBoardChanged(position);
        observer->onTurnChanged(turn);
    }
    bool makeHumanMove(Position move) override {
        requests.push_back(move);
        return acceptMove;
    }
    void requestUndo() override { ++undos; }
    void respondToUndo(bool accepted) override { undoAccepted = accepted; }
    void requestRestart() override { ++restarts; }
    void respondToRestart(bool accepted) override { restartAccepted = accepted; }
    const Board& board() const override { return position; }
    Cell currentPlayer() const override { return turn; }
    bool isGameOver() const override { return finished; }
    std::optional<Cell> winner() const override { return result; }

    void mark(Position move, Cell side, int moveNumber) {
        position.set(move.row, move.col, side);
        observer->onBoardChanged(position);
        observer->onMoveApplied({move, side}, moveNumber);
    }
    void nextTurn(Cell side) {
        turn = side;
        observer->onTurnChanged(side);
    }
    void finish(std::optional<Cell> winner) {
        finished = true;
        result = winner;
        observer->onGameOver(winner);
    }

    Board position;
    quint16 port;
    IGameObserver* observer = nullptr;
    Cell turn = Cell::X;
    bool acceptMove = true;
    bool finished = false;
    bool resumed = false;
    int starts = 0;
    int undos = 0;
    int restarts = 0;
    std::optional<Cell> result;
    std::optional<bool> undoAccepted;
    std::optional<bool> restartAccepted;
    std::vector<Position> requests;
};

struct CatalogScript {
    bool starts = true;
    std::vector<FoundGame> games;
    std::string query;
};

class ScriptedCatalog final : public GuiCatalog {
public:
    explicit ScriptedCatalog(CatalogScript& script) : script_(script) {}
    void setOnChanged(std::function<void()> changed) override { changed_ = std::move(changed); }
    bool start() override { return script_.starts; }
    void stop() override {}
    std::vector<FoundGame> findByName(const std::string& query) const override {
        script_.query = query;
        return script_.games;
    }
    QString errorString() const override { return QStringLiteral("discovery unavailable"); }

private:
    CatalogScript& script_;
    std::function<void()> changed_;
};

class ScriptedBackend final : public GuiBackend {
public:
    std::unique_ptr<GuiSession> newLocal(const SessionConfig& settings) override {
        config = settings;
        if (!canStart) return {};
        return session(settings.mode.boardSize);
    }

    std::unique_ptr<GuiSession> restoreLocal(const SessionConfig& settings,
                                             const std::vector<Position>& moves) override {
        config = settings;
        restoredMoves = moves;
        if (!canRestore) return {};
        auto restored = session(settings.mode.boardSize);
        restored->position = restoredBoard;
        restored->turn = restoredTurn;
        return restored;
    }

    GuiHostResult host(const GameMode& mode, HostSide side,
                       const QString& name, quint16 port) override {
        hostedMode = mode;
        hostedSide = side;
        hostedName = name;
        requestedPort = port;
        if (!canHost) return {{}, QStringLiteral("port unavailable")};
        return {session(mode.boardSize, port), {}};
    }

    std::unique_ptr<GuiSession> join(const QString& address, quint16 port) override {
        joinedAddress = address;
        requestedPort = port;
        if (!canJoin) return {};
        return session(3);
    }

    QStringList localAddresses() const override { return {QStringLiteral("192.0.2.10")}; }
    bool validGameName(const QString& name) const override { return !name.trimmed().isEmpty(); }
    std::unique_ptr<GuiCatalog> makeCatalog() override {
        return std::make_unique<ScriptedCatalog>(catalog);
    }

    bool canStart = true;
    bool canRestore = true;
    bool canHost = true;
    bool canJoin = true;
    std::optional<SessionConfig> config;
    std::vector<Position> restoredMoves;
    Board restoredBoard{3};
    Cell restoredTurn = Cell::X;
    std::optional<GameMode> hostedMode;
    std::optional<HostSide> hostedSide;
    QString hostedName;
    QString joinedAddress;
    quint16 requestedPort = 0;
    CatalogScript catalog;
    ScriptedSession* active = nullptr;

private:
    std::unique_ptr<ScriptedSession> session(int size, quint16 port = 0) {
        auto result = std::make_unique<ScriptedSession>(size, port);
        active = result.get();
        return result;
    }
};
