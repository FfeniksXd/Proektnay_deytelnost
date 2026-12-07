#include "gameboard.h"
#include "gamewindow.h"
#include "sessionbinding.h"
#include "localgame.h"
#include "stubs/scriptedbackend.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QSettings>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>

namespace {
struct Ui {
    ScriptedBackend backend;
    GameWindow window;
    SessionBinding binding{window, backend};
    GameBoard* board = window.findChild<GameBoard*>();

    Ui() { window.show(); }

    template<typename Control>
    Control* control(const char* name) { return window.findChild<Control*>(name); }

    bool enabled(const char* name) { return control<QPushButton>(name)->isEnabled(); }
    void click(const char* name) { QTest::mouseClick(control<QPushButton>(name), Qt::LeftButton); }
    QString status() { return control<QLabel>("status")->text(); }

    void network(const std::function<void(QDialog&)>& interact) {
        bool opened = false;
        QTimer action;
        action.setSingleShot(true);
        QObject::connect(&action, &QTimer::timeout, &window, [this, &opened, &interact] {
            auto* dialog = control<QDialog>("terminal");
            if (!dialog) return;
            opened = true;
            interact(*dialog);
            if (dialog->isVisible()) dialog->reject();
        });
        action.start(0);
        click("networkGame");
        QVERIFY(opened);
    }

    void join() {
        network([](QDialog& dialog) {
            dialog.findChild<QTabWidget*>("networkTabs")->setCurrentIndex(1);
            QVERIFY(!dialog.findChild<QPushButton*>("joinNetworkGame")->isEnabled());
            dialog.findChild<QLineEdit*>("networkAddress")->setText("192.0.2.22");
            dialog.findChild<QSpinBox*>("networkPort")->setValue(45501);
            QTest::mouseClick(dialog.findChild<QPushButton*>("joinNetworkGame"), Qt::LeftButton);
        });
    }
};
}

class GuiUnitTest final : public QObject {
    Q_OBJECT
    QTemporaryDir directory_;

private slots:
    void initTestCase() {
        QVERIFY(directory_.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory_.path());
    }

    void init() { QVERIFY(discardLocalGame()); }

    void menuAndSizeValidation() {
        Ui ui;
        QVERIFY(ui.enabled("newGame"));
        QVERIFY(ui.enabled("networkGame"));
        QVERIFY(!ui.enabled("continueGame"));
        QVERIFY(!ui.enabled("undoMove"));
        QVERIFY(!ui.enabled("restartGame"));
        QVERIFY(!ui.board->isEnabled());
        auto* size = ui.control<QLineEdit>("boardSize");
        for (const auto& invalid : {QString(), QString("2"), QString("21")}) {
            size->setText(invalid);
            ui.click("newGame");
            QVERIFY(!ui.backend.config.has_value());
        }
        size->setText("4");
        QVERIFY(ui.control<QLabel>("winLength")->text().endsWith("4"));
        ui.click("newGame");
        QVERIFY(ui.backend.config.has_value());
        QCOMPARE(ui.backend.config->mode.boardSize, 4);
        QCOMPARE(ui.backend.config->mode.winLength, 4);
        QCOMPARE(ui.backend.config->playerX, PlayerType::Human);
        QCOMPARE(ui.backend.config->playerO, PlayerType::Human);
        QCOMPARE(ui.backend.active->starts, 1);
    }

    void botSettingsAndScriptedTurn() {
        Ui ui;
        auto* side = ui.control<QComboBox>("botHumanSide");
        auto* difficulty = ui.control<QComboBox>("botDifficulty");
        QVERIFY(!side->isVisible());
        QVERIFY(!difficulty->isEnabled());
        ui.control<QRadioButton>("botMode")->setChecked(true);
        QVERIFY(side->isVisible());
        QCOMPARE(difficulty->count(), 3);
        side->setCurrentIndex(side->findData(static_cast<int>(Cell::O)));
        difficulty->setCurrentIndex(difficulty->findData(3));
        ui.click("newGame");
        QVERIFY(ui.backend.config.has_value());
        QCOMPARE(ui.backend.config->playerX, PlayerType::AI);
        QCOMPARE(ui.backend.config->playerO, PlayerType::Human);
        QCOMPARE(ui.backend.config->aiDifficulty, 3);

        auto& game = *ui.backend.active;
        QVERIFY(!ui.board->isEnabled());
        game.observer->onThinkingChanged(Cell::X, true);
        QVERIFY(ui.status().contains(QStringLiteral("ОЖИДАНИЕ ХОДА")));
        game.mark({1, 0}, Cell::X, 1);
        game.nextTurn(Cell::O);
        QCOMPARE(ui.board->displayedCell(1, 0), Cell::X);
        QVERIFY(ui.status().endsWith("O"));
        QVERIFY(ui.board->isEnabled());
        QVERIFY(!ui.enabled("undoMove"));
    }

    void mouseKeyboardAndRejectedMove() {
        Ui ui;
        ui.click("newGame");
        auto& game = *ui.backend.active;
        QTest::mouseClick(ui.board, Qt::LeftButton, Qt::NoModifier, ui.board->rect().center());
        QCOMPARE(game.requests.size(), 1u);
        QCOMPARE(game.requests.front().row, 1);
        QCOMPARE(game.requests.front().col, 1);
        game.mark({1, 1}, Cell::X, 1);
        game.nextTurn(Cell::O);
        QTest::mouseClick(ui.board, Qt::LeftButton, Qt::NoModifier, ui.board->rect().center());
        QCOMPARE(game.requests.size(), 1u);
        game.acceptMove = false;
        QTest::keyClick(ui.board, Qt::Key_Right);
        QTest::keyClick(ui.board, Qt::Key_Return);
        QCOMPARE(game.requests.size(), 2u);
        QCOMPARE(game.requests.back().col, 2);
        QCOMPARE(ui.board->displayedCell(1, 2), Cell::Empty);
        QVERIFY(ui.status().contains(QStringLiteral("ХОД НЕ ПРИНЯТ")));
        QTest::keyClick(ui.board, Qt::Key_Left);
        QTest::keyClick(ui.board, Qt::Key_Down);
        QTest::keyClick(ui.board, Qt::Key_Space);
        QCOMPARE(game.requests.size(), 3u);
        QCOMPARE(game.requests.back().row, 2);
        QCOMPARE(game.requests.back().col, 1);
    }

    void failedLocalCreation() {
        Ui ui;
        ui.backend.canStart = false;
        ui.click("newGame");
        QVERIFY(!ui.binding.controller());
        QVERIFY(!ui.board->isEnabled());
        QVERIFY(ui.status().contains(QStringLiteral("НЕ УДАЛОСЬ СОЗДАТЬ")));
    }

    void victoryAndDraw() {
        Ui ui;
        for (const auto result : {std::optional<Cell>(Cell::O), std::optional<Cell>{}}) {
            ui.click("newGame");
            auto& game = *ui.backend.active;
            game.mark({0, 0}, Cell::X, 1);
            game.finish(result);
            const auto expected = result ? QStringLiteral("ПОБЕДИЛ: O") : QStringLiteral("НИЧЬЯ");
            QCOMPARE(ui.status(), expected);
            QVERIFY(!ui.board->isEnabled());
            QVERIFY(ui.enabled("restartGame"));
            QVERIFY(!ui.enabled("continueGame"));
            QTest::keyClick(ui.board, Qt::Key_Space);
            QVERIFY(game.requests.empty());
        }
    }

    void undoRestartAndSave() {
        Ui ui;
        ui.click("newGame");
        auto& game = *ui.backend.active;
        game.mark({0, 1}, Cell::X, 1);
        game.nextTurn(Cell::O);
        QVERIFY(ui.enabled("continueGame"));
        const auto saved = loadLocalGame();
        QVERIFY(saved.has_value());
        QCOMPARE(saved->moves.size(), 1u);
        QCOMPARE(saved->moves.front().col, 1);
        ui.click("undoMove");
        QCOMPARE(game.undos, 1);
        game.position.reset();
        game.observer->onBoardChanged(game.position);
        game.nextTurn(Cell::X);
        QCOMPARE(ui.board->displayedCell(0, 1), Cell::Empty);
        QVERIFY(!ui.enabled("undoMove"));
        QVERIFY(!loadLocalGame().has_value());
        ui.click("restartGame");
        QCOMPARE(game.restarts, 1);
    }

    void restoresSettingsAndRejectsBadSave() {
        const SessionConfig settings{{"Classic", 4, 4, false}, PlayerType::AI, PlayerType::Human, 3};
        QVERIFY(saveLocalGame(settings, {{{0, 0}, Cell::X}}));
        Ui ui;
        ui.backend.restoredBoard = Board(4);
        ui.backend.restoredBoard.set(0, 0, Cell::X);
        ui.backend.restoredTurn = Cell::O;
        QVERIFY(ui.enabled("continueGame"));
        ui.click("continueGame");
        QVERIFY(ui.backend.config.has_value());
        QCOMPARE(ui.backend.config->aiDifficulty, 3);
        QCOMPARE(ui.backend.restoredMoves.size(), 1u);
        QVERIFY(ui.backend.active->resumed);
        QCOMPARE(ui.control<QLineEdit>("boardSize")->text(), QString("4"));
        QCOMPARE(ui.board->displayedCell(0, 0), Cell::X);
        QVERIFY(ui.board->isEnabled());

        ui.backend.canRestore = false;
        ui.click("continueGame");
        QVERIFY(ui.status().contains(QStringLiteral("ПОВРЕЖДЕНО")));
        QVERIFY(!loadLocalGame().has_value());
        QVERIFY(!ui.enabled("continueGame"));
    }

    void hostSettingsAndListeningError() {
        Ui ui;
        ui.control<QLineEdit>("boardSize")->setText("4");
        const auto submit = [](QDialog& dialog) {
            auto* button = dialog.findChild<QPushButton*>("hostNetworkGame");
            auto* name = dialog.findChild<QLineEdit*>("networkGameName");
            name->clear();
            QVERIFY(!button->isEnabled());
            name->setText("GUI room");
            auto* side = dialog.findChild<QComboBox*>("networkHostSide");
            side->setCurrentIndex(side->findData(static_cast<int>(HostSide::O)));
            dialog.findChild<QSpinBox*>("networkHostPort")->setValue(45502);
            QTest::mouseClick(button, Qt::LeftButton);
        };
        ui.backend.canHost = false;
        ui.network(submit);
        QVERIFY(ui.status().contains("port unavailable"));
        QVERIFY(!ui.board->isEnabled());
        ui.backend.canHost = true;
        ui.network(submit);
        QCOMPARE(ui.backend.hostedName, QString("GUI room"));
        QCOMPARE(ui.backend.requestedPort, 45502);
        QVERIFY(ui.backend.hostedSide == HostSide::O);
        QVERIFY(ui.backend.hostedMode.has_value());
        QCOMPARE(ui.backend.hostedMode->winLength, 4);
        QVERIFY(ui.status().contains("45502"));
        QVERIFY(!ui.board->isEnabled());
    }

    void joinAndConnectionEvents() {
        Ui ui;
        ui.backend.canJoin = false;
        ui.join();
        QVERIFY(ui.status().contains(QStringLiteral("НЕ УДАЛОСЬ НАЧАТЬ")));
        ui.backend.canJoin = true;
        ui.join();
        QCOMPARE(ui.backend.joinedAddress, QString("192.0.2.22"));
        QCOMPARE(ui.backend.requestedPort, 45501);
        auto& game = *ui.backend.active;
        QVERIFY(!ui.board->isEnabled());
        game.observer->onGameStarted(Cell::X);
        game.nextTurn(Cell::X);
        QVERIFY(ui.board->isEnabled());
        QVERIFY(ui.control<QLabel>("networkSide")->text().contains("X"));
        game.observer->onOpponentDisconnected(30);
        QVERIFY(!ui.board->isEnabled());
        QVERIFY(ui.status().contains("30"));
        game.observer->onOpponentReconnected();
        QVERIFY(!ui.board->isEnabled());
        game.nextTurn(Cell::X);
        QVERIFY(ui.board->isEnabled());
        game.observer->onError("bad_message", "invalid message");
        QVERIFY(ui.status().contains("invalid message"));
        game.observer->onGameAborted("connection lost");
        QCOMPARE(ui.status(), QString("connection lost"));
        QVERIFY(!ui.board->isEnabled());
    }

    void lanCatalogSelection() {
        Ui ui;
        ui.backend.catalog.games = {{"Demo room", "192.0.2.21", 45503, 4, 4, false, true},
                                    {"Closed", "192.0.2.22", 45504, 4, 4, false, false}};
        ui.network([&ui](QDialog& dialog) {
            dialog.findChild<QTabWidget*>("networkTabs")->setCurrentIndex(1);
            auto* list = dialog.findChild<QListWidget*>("lanGames");
            QCOMPARE(list->count(), 1);
            dialog.findChild<QLineEdit*>("lanGameSearch")->setText("Demo");
            QCOMPARE(ui.backend.catalog.query, std::string("Demo"));
            list->setCurrentRow(0);
            QTest::mouseClick(dialog.findChild<QPushButton*>("joinNetworkGame"), Qt::LeftButton);
        });
        QCOMPARE(ui.backend.joinedAddress, QString("192.0.2.21"));
        QCOMPARE(ui.backend.requestedPort, 45503);
    }

    void networkConsentAndMalformedBoard() {
        Ui ui;
        ui.join();
        auto& game = *ui.backend.active;
        game.observer->onGameStarted(Cell::X);
        game.nextTurn(Cell::X);
        game.observer->onUndoRequested();
        QVERIFY(!ui.board->isEnabled());
        auto* consent = QApplication::activeModalWidget();
        QVERIFY(consent);
        QTest::mouseClick(consent->findChild<QPushButton*>("acceptNetworkRequest"), Qt::LeftButton);
        QVERIFY(game.undoAccepted == true);
        QVERIFY(ui.board->isEnabled());
        game.observer->onRestartRequested();
        consent = QApplication::activeModalWidget();
        QVERIFY(consent);
        QTest::mouseClick(consent->findChild<QPushButton*>("declineNetworkRequest"), Qt::LeftButton);
        QVERIFY(game.restartAccepted == false);

        game.observer->onBoardChanged(Board(2));
        game.nextTurn(Cell::X);
        QVERIFY(!ui.board->isEnabled());
        QVERIFY(ui.status().contains(QStringLiteral("НЕДОПУСТИМЫЙ РАЗМЕР")));
    }
};

QTEST_MAIN(GuiUnitTest)
#include "gui_unit_test.moc"
