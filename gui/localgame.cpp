#include "localgame.h"
#include "winlength.h"

#include <QSettings>
#include <QVariant>

namespace {
constexpr auto saveKey = "localGame";
constexpr int formatVersion = 2;

QSettings settings() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, "TicTacToe", "TicTacToe");
}
}

std::optional<LocalGameSave> loadLocalGame() {
    auto store = settings();
    const auto record = store.value(saveKey).toMap();
    const int version = record.value("version").toInt();
    if (version != 1 && version != formatVersion) return std::nullopt;

    const int size = record.value("size").toInt();
    const int difficulty = record.value("difficulty").toInt();
    if (size < 3 || size > 20 || difficulty < 1 || difficulty > 3) return std::nullopt;
    const auto savedMoves = record.value("moves").toList();
    if (savedMoves.isEmpty() || savedMoves.size() > size * size) return std::nullopt;

    const QString botSide = version == 1
        ? (record.value("bot").toBool() ? QStringLiteral("O") : QStringLiteral("none"))
        : record.value("botSide").toString();
    if (botSide != "X" && botSide != "O" && botSide != "none") return std::nullopt;
    LocalGameSave save{{{"Classic", size, classicWinLength(size), false},
                        botSide == "X" ? PlayerType::AI : PlayerType::Human,
                        botSide == "O" ? PlayerType::AI : PlayerType::Human, difficulty}, {}};
    for (const auto& cell : savedMoves) {
        bool valid = false;
        const int index = cell.toInt(&valid);
        if (!valid || index < 0 || index >= size * size) return std::nullopt;
        save.moves.push_back({index / size, index % size});
    }
    return save;
}

bool saveLocalGame(const SessionConfig& config, const std::vector<MoveRecord>& history) {
    auto store = settings();
    QVariantList moves;
    for (const auto& move : history) {
        moves.append(move.pos.row * config.mode.boardSize + move.pos.col);
    }
    const QVariantMap data{{"version", formatVersion}, {"size", config.mode.boardSize},
                           {"botSide", config.playerX == PlayerType::AI ? QStringLiteral("X") :
                                       config.playerO == PlayerType::AI ? QStringLiteral("O") : QStringLiteral("none")},
                           {"difficulty", config.aiDifficulty}, {"moves", moves}};
    store.setValue(saveKey, data);
    store.sync();
    return store.status() == QSettings::NoError;
}

bool discardLocalGame() {
    auto store = settings();
    store.remove(saveKey);
    store.sync();
    return store.status() == QSettings::NoError;
}
