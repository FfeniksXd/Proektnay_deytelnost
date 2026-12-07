#include "guibackend.h"
#include "sessionbinding.h"

#include "AIFactory.h"
#include "GameName.h"
#include "HostedGame.h"
#include "JoinedGame.h"
#include "LanGameCatalog.h"

#include <utility>

namespace {
// During restoration the bot supplies its previous moves. The real AI takes
// over once the reconstructed board has been attached to the window.
class RestoringPlayer final : public IPlayer {
public:
    RestoringPlayer(std::unique_ptr<IPlayer> player, std::vector<Position> moves)
        : player_(std::move(player)), moves_(std::move(moves)) {}

    void requestMove(const Board& board, const GameRules& rules, Cell side, MoveCallback answer) override {
        if (!restoring_) {
            player_->requestMove(board, rules, side, std::move(answer));
        } else if (nextMove_ < moves_.size()) {
            answer(moves_[nextMove_++]);
        } else {
            pending_ = [this, board, rules, side, answer = std::move(answer)]() mutable {
                player_->requestMove(board, rules, side, std::move(answer));
            };
        }
    }

    void cancel() override {
        pending_ = {};
        player_->cancel();
    }

    void resume() {
        restoring_ = false;
        if (auto request = std::exchange(pending_, {})) request();
    }

private:
    std::unique_ptr<IPlayer> player_;
    std::vector<Position> moves_;
    std::size_t nextMove_ = 0;
    bool restoring_ = true;
    std::function<void()> pending_;
};

class LocalSession final : public GuiSession {
public:
    explicit LocalSession(const SessionConfig& config)
        : game_(std::make_unique<GameSession>(config)) {}

    LocalSession(const SessionConfig& config, std::unique_ptr<RestoringPlayer> bot)
        : bot_(bot.get()) {
        std::unique_ptr<IPlayer> x;
        std::unique_ptr<IPlayer> o;
        if (config.playerX == PlayerType::AI) x = std::move(bot);
        else o = std::move(bot);
        game_ = std::make_unique<GameSession>(config.mode, std::move(x), std::move(o));
    }

    IGameController& controller() override { return *game_; }

    void resume() override {
        if (bot_) bot_->resume();
    }

private:
    RestoringPlayer* bot_ = nullptr;
    std::unique_ptr<GameSession> game_;
};

template<typename Game>
class NetworkSession final : public GuiSession {
public:
    explicit NetworkSession(std::unique_ptr<Game> game, quint16 port = 0)
        : game_(std::move(game)), port_(port) {}

    IGameController& controller() override { return *game_->controller(); }
    quint16 listeningPort() const override { return port_; }

private:
    std::unique_ptr<Game> game_;
    quint16 port_;
};

class NetworkCatalog final : public GuiCatalog {
public:
    void setOnChanged(std::function<void()> changed) override { catalog_.setOnChanged(std::move(changed)); }
    bool start() override { return catalog_.start(); }
    void stop() override { catalog_.stop(); }
    std::vector<FoundGame> findByName(const std::string& query) const override {
        return catalog_.findByName(query);
    }
    QString errorString() const override { return catalog_.errorString(); }

private:
    LanGameCatalog catalog_;
};

class SessionBackend final : public GuiBackend {
public:
    std::unique_ptr<GuiSession> newLocal(const SessionConfig& config) override {
        return std::make_unique<LocalSession>(config);
    }

    std::unique_ptr<GuiSession> restoreLocal(const SessionConfig& config,
                                             const std::vector<Position>& moves) override {
        Board expected(config.mode.boardSize);
        std::vector<Position> humanMoves;
        std::vector<Position> botMoves;
        Cell side = Cell::X;
        for (const auto& move : moves) {
            if (!expected.isEmpty(move.row, move.col)) return {};
            expected.set(move.row, move.col, side);
            const auto type = side == Cell::X ? config.playerX : config.playerO;
            (type == PlayerType::AI ? botMoves : humanMoves).push_back(move);
            side = side == Cell::X ? Cell::O : Cell::X;
        }

        std::unique_ptr<RestoringPlayer> bot;
        if (config.playerX == PlayerType::AI || config.playerO == PlayerType::AI) {
            bot = std::make_unique<RestoringPlayer>(createAI(config.aiDifficulty), std::move(botMoves));
        }
        auto restored = std::make_unique<LocalSession>(config, std::move(bot));
        auto& game = restored->controller();
        game.start();
        for (const auto& move : humanMoves) {
            if (!game.makeHumanMove(move)) return {};
        }
        if (game.isGameOver() || game.currentPlayer() != side || game.board().cells() != expected.cells()) {
            return {};
        }
        return restored;
    }

    GuiHostResult host(const GameMode& mode, HostSide side, const QString& name, quint16 port) override {
        auto game = std::make_unique<HostedGame>(mode, side);
        if (!game->start(name, port)) return {{}, game->errorString()};
        const auto actualPort = game->port();
        return {std::make_unique<NetworkSession<HostedGame>>(std::move(game), actualPort), {}};
    }

    std::unique_ptr<GuiSession> join(const QString& address, quint16 port) override {
        auto game = std::make_unique<JoinedGame>();
        if (!game->connectToHost(address, port)) return {};
        return std::make_unique<NetworkSession<JoinedGame>>(std::move(game));
    }

    QStringList localAddresses() const override { return HostedGame::localAddresses(); }
    bool validGameName(const QString& name) const override {
        return gamename::sanitize(name.toStdString()).has_value();
    }

    std::unique_ptr<GuiCatalog> makeCatalog() override { return std::make_unique<NetworkCatalog>(); }
};

GuiBackend& sessionBackend() {
    static SessionBackend backend;
    return backend;
}
} // namespace

SessionBinding::SessionBinding(GameWindow& window)
    : SessionBinding(window, sessionBackend()) {}
