#include "gameboard.h"
#include "gamewindow.h"
#include "sessionbinding.h"
#include "HostedGame.h"

#include <QApplication>
#include <QDialog>
#include <QComboBox>
#include <QSettings>
#include <QLabel>
#include <QLineEdit>
#include <QSignalSpy>
#include <QVariantMap>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <algorithm>


namespace {
struct Ui {
    Ui() {
        window.show();
        QApplication::processEvents();
    }

    QPushButton* button(const char* name) {
        return window.findChild<QPushButton*>(name);
    }

    bool clickButton(const char* name) {
        auto* control = button(name);
        if (!control || !control->isEnabled()) {
            return false;
        }
        QTest::mouseClick(control, Qt::LeftButton);
        return true;
    }

    void joinLocalhost(quint16 port) {
        QTimer::singleShot(0, &window, [this, port] {
            auto* dialog = window.findChild<QDialog*>("terminal");
            if (!dialog) {
                return;
            }
            auto* tabs = dialog->findChild<QTabWidget*>("networkTabs");
            auto* address = dialog->findChild<QLineEdit*>("networkAddress");
            auto* portInput = dialog->findChild<QSpinBox*>("networkPort");
            auto* join = dialog->findChild<QPushButton*>("joinNetworkGame");
            if (!tabs || !address || !portInput || !join) {
                dialog->reject();
                QFAIL("Network dialog controls are missing");
            }
            tabs->setCurrentIndex(1);
            address->setText(QStringLiteral("127.0.0.1"));
            portInput->setValue(port);
            QTest::mouseClick(join, Qt::LeftButton);
            if (dialog->isVisible()) {
                dialog->reject();
                QFAIL("The Join button did not submit the network dialog");
            }
        });
        QVERIFY(clickButton("networkGame"));
    }

    QString status() const {
        const auto* label = window.findChild<QLabel*>("status");
        return label ? label->text() : QString{};
    }

    void clickCell(int side, int row, int column) {
        const int cellSize = (std::min(board->width(), board->height()) - 4) / side;
        const int x = (board->width() - side * cellSize) / 2;
        const int y = (board->height() - side * cellSize) / 2;
        QTest::mouseClick(board, Qt::LeftButton, Qt::NoModifier,
                         {x + column * cellSize + cellSize / 2, y + row * cellSize + cellSize / 2});
    }

    GameWindow window;
    SessionBinding binding{window};
    GameBoard* board = window.findChild<GameBoard*>();
};

}

class GuiSessionTest : public QObject {
    Q_OBJECT

    QTemporaryDir settings_;

private slots:
    void initTestCase() {
        QVERIFY(settings_.isValid());
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, settings_.path());
    }

    void init() {
        QSettings store(QSettings::IniFormat, QSettings::UserScope, "TicTacToe", "TicTacToe");
        store.clear();
        store.sync();
        QCOMPARE(store.status(), QSettings::NoError);
    }

    void sizeBoundariesAndWinLength_data() {
        QTest::addColumn<QString>("input");
        QTest::addColumn<int>("length");
        QTest::newRow("empty") << QString() << 0;
        QTest::newRow("too-small") << QString("2") << 0;
        QTest::newRow("3") << QString("3") << 3;
        QTest::newRow("4") << QString("4") << 4;
        QTest::newRow("5") << QString("5") << 4;
        QTest::newRow("6") << QString("6") << 5;
        QTest::newRow("20") << QString("20") << 5;
        QTest::newRow("too-large") << QString("21") << 0;
    }

    void sizeBoundariesAndWinLength() {
        QFETCH(QString, input);
        QFETCH(int, length);
        Ui ui;
        auto* entry = ui.window.findChild<QLineEdit*>("boardSize");
        auto* preview = ui.window.findChild<QLabel*>("winLength");
        QVERIFY(entry && preview && ui.button("newGame"));
        entry->setText(input);
        QCOMPARE(ui.button("newGame")->isEnabled(), length > 0);
        const auto expected = length ? QString::number(length) : QStringLiteral("—");
        QCOMPARE(preview->text(), QStringLiteral("В ряд для победы: %1").arg(expected));
        if (length) {
            QVERIFY(ui.clickButton("newGame"));
            QCOMPARE(ui.binding.controller()->board().size(), input.toInt());
            if (input == "20") {
                ui.clickCell(20, 19, 19);
                QCOMPARE(ui.board->displayedCell(19, 19), Cell::X);
            }
        }
    }

    void arrowKeysEnterAndSpaceChangeBoard() {
        Ui ui;
        QVERIFY(ui.clickButton("newGame"));
        QSignalSpy activation(ui.board, &GameBoard::cellActivated);
        QVERIFY(activation.isValid());
        QTest::keyClick(ui.board, Qt::Key_Left);
        QTest::keyClick(ui.board, Qt::Key_Up);
        QTest::keyClick(ui.board, Qt::Key_Right);
        QTest::keyClick(ui.board, Qt::Key_Down);
        QCOMPARE(activation.size(), 0);
        QTest::keyClick(ui.board, Qt::Key_Return);
        QCOMPARE(ui.board->displayedCell(1, 1), Cell::X);
        QTest::keyClick(ui.board, Qt::Key_Space);
        QCOMPARE(activation.size(), 1);
        QTest::keyClick(ui.board, Qt::Key_Left);
        QTest::keyClick(ui.board, Qt::Key_Up);
        QTest::keyClick(ui.board, Qt::Key_Space);
        QCOMPARE(ui.board->displayedCell(0, 0), Cell::O);
        QTest::keyClick(ui.board, Qt::Key_Right);
        QTest::keyClick(ui.board, Qt::Key_Enter);
        QCOMPARE(ui.board->displayedCell(0, 1), Cell::X);
        QCOMPARE(activation.size(), 3);
    }

    void continueRestoresLocalBoardTurnAndUndo() {
        {
            Ui first;
            QVERIFY(first.button("continueGame"));
            QVERIFY(!first.button("continueGame")->isEnabled());
            first.window.findChild<QLineEdit*>("boardSize")->setText("5");
            QVERIFY(first.clickButton("newGame"));
            first.clickCell(5, 2, 1);
            first.clickCell(5, 3, 0);
            QVERIFY(first.button("continueGame")->isEnabled());
        }
        Ui next;
        QVERIFY(next.clickButton("continueGame"));
        QCOMPARE(next.binding.controller()->board().size(), 5);
        QCOMPARE(next.board->displayedCell(2, 1), Cell::X);
        QCOMPARE(next.board->displayedCell(3, 0), Cell::O);
        QCOMPARE(next.status(), QStringLiteral("ХОД: X"));
        QVERIFY(next.clickButton("undoMove"));
        QCOMPARE(next.board->displayedCell(3, 0), Cell::Empty);
        QCOMPARE(next.status(), QStringLiteral("ХОД: O"));
        QVERIFY(next.clickButton("restartGame"));
        QVERIFY(!next.button("continueGame")->isEnabled());
    }


    void restoresBotModeAndDifficulty() {
        {
            Ui first;
            auto* mode = first.window.findChild<QRadioButton*>("botMode");
            auto* difficulty = first.window.findChild<QComboBox*>("botDifficulty");
            QVERIFY(mode && difficulty && !difficulty->isEnabled());
            mode->setChecked(true);
            QVERIFY(difficulty->isEnabled());
            difficulty->setCurrentIndex(difficulty->findData(2));
            QVERIFY(first.clickButton("newGame"));
            first.clickCell(3, 0, 0);

            // Ждём завершения асинхронного хода бота.
            QTRY_COMPARE_WITH_TIMEOUT(
                first.binding.controller()->currentPlayer(),
                Cell::X, 5000);
        }

        Ui next;
        QVERIFY(next.clickButton("continueGame"));

        QTRY_COMPARE_WITH_TIMEOUT(
            next.binding.controller()->currentPlayer(),
            Cell::X, 5000);

        QVERIFY(next.window.findChild<QRadioButton*>("botMode")->isChecked());
        QCOMPARE(next.window.findChild<QComboBox*>("botDifficulty")->currentData().toInt(), 2);
        QCOMPARE(next.board->displayedCell(0, 0), Cell::X);
        const auto cells = next.binding.controller()->board().cells();
        QCOMPARE(std::count(cells.begin(), cells.end(), Cell::O), 1);
    }


    void rejectsCorruptLocalHistory() {
        QSettings store(QSettings::IniFormat, QSettings::UserScope, "TicTacToe", "TicTacToe");
        store.setValue("localGame", QVariantMap{{"version", 1}, {"size", 3}, {"difficulty", 1},
                                               {"moves", QVariantList{4, 4}}});
        store.sync();
        Ui ui;
        QVERIFY(ui.clickButton("continueGame"));
        QVERIFY(!ui.binding.controller());
        QVERIFY(!ui.button("continueGame")->isEnabled());
        QCOMPARE(ui.status(), QStringLiteral("СОХРАНЕНИЕ ПАРТИИ ПОВРЕЖДЕНО"));
    }

    void botSideRoundTrip_data() {
        QTest::addColumn<int>("side");
        QTest::addColumn<int>("level");
        for (Cell side : {Cell::X, Cell::O}) {
            for (int level : {1,2,3}) {
                const auto name = QString("%1-level-%2").arg(side == Cell::X ? "X" : "O").arg(level);
                QTest::newRow(qPrintable(name)) << static_cast<int>(side) << level;
            }
        }
    }


    void botSideRoundTrip() {
        QFETCH(int, side);
        QFETCH(int, level);
        const Cell human = static_cast<Cell>(side);
        const bool botOpens = human == Cell::O;
        std::vector<Cell> saved;

        {
            Ui ui;
            auto* mode = ui.window.findChild<QRadioButton*>("botMode");
            auto* levelBox = ui.window.findChild<QComboBox*>("botDifficulty");
            auto* sideBox = ui.window.findChild<QComboBox*>("botHumanSide");
            QVERIFY(mode && levelBox && sideBox && !sideBox->isVisible());
            mode->setChecked(true);
            QVERIFY(sideBox->isVisible());
            sideBox->setCurrentIndex(sideBox->findData(side));
            levelBox->setCurrentIndex(levelBox->findData(level));
            ui.window.findChild<QLineEdit*>("boardSize")->setText("4");
            QVERIFY(ui.clickButton("newGame"));

            const auto* c = ui.binding.controller();

            // Если бот ходит первым, ждём его хода.
            QTRY_COMPARE_WITH_TIMEOUT(c->currentPlayer(), human, 10000);

            auto opening = c->board().cells();
            QCOMPARE(std::count(opening.begin(),opening.end(),Cell::X), botOpens ? 1 : 0);
            QCOMPARE(c->currentPlayer(), human);
            QVERIFY(!ui.button("undoMove")->isEnabled());

            const int empty = int(std::find(opening.begin(), opening.end(), Cell::Empty)-opening.begin());
            ui.clickCell(4, empty/4, empty%4);

            // Ждём ответного хода бота.
            QTRY_COMPARE_WITH_TIMEOUT(c->currentPlayer(), human, 10000);

            saved = c->board().cells();
            QCOMPARE(saved[empty], human);
            QCOMPARE(std::count(saved.begin(),saved.end(),Cell::Empty), botOpens ? 13 : 14);
            QCOMPARE(c->currentPlayer(), human);
        }

        Ui next;
        QVERIFY(next.clickButton("continueGame"));
        auto* c = next.binding.controller();
        QCOMPARE(c->board().size(), 4);
        QCOMPARE(c->board().cells(), saved);
        QCOMPARE(c->currentPlayer(), human);
        QCOMPARE(next.window.findChild<QComboBox*>("botHumanSide")->currentData().toInt(), side);
        QCOMPARE(next.window.findChild<QComboBox*>("botDifficulty")->currentData().toInt(), level);

        QVERIFY(next.clickButton("undoMove"));
        auto afterUndo = c->board().cells();
        QCOMPARE(std::count(afterUndo.begin(),afterUndo.end(),Cell::X), botOpens ? 1 : 0);

        if (botOpens) {
            auto first = std::find(afterUndo.begin(),afterUndo.end(),Cell::X);
            QCOMPARE(saved[first-afterUndo.begin()],Cell::X);
        }

        QVERIFY(!next.button("undoMove")->isEnabled());
        QVERIFY(next.clickButton("restartGame"));

        // После перезапуска бот также может ходить первым.
        QTRY_COMPARE_WITH_TIMEOUT(c->currentPlayer(), human, 10000);

        auto restarted = c->board().cells();
        QCOMPARE(std::count(restarted.begin(),restarted.end(),Cell::X),botOpens ? 1 : 0);
    }


    void migratesVersionOneBotSaveOnFourByFour() {
        QSettings store(QSettings::IniFormat, QSettings::UserScope, "TicTacToe", "TicTacToe");
        store.setValue("localGame", QVariantMap{{"version",1},{"size",4},{"difficulty",2},
                           {"bot",true},{"moves",QVariantList{0,4}}});
        store.sync();
        Ui ui;
        QVERIFY(ui.clickButton("continueGame"));
        QCOMPARE(ui.binding.controller()->currentPlayer(),Cell::X);
        QCOMPARE(ui.board->displayedCell(1,0),Cell::O);
        QCOMPARE(ui.window.findChild<QComboBox*>("botHumanSide")->currentText(),QString("X"));
        store.sync();
        QCOMPARE(store.value("localGame").toMap().value("version").toInt(),2);
    }

    void singleSizeStartsSessionAndClickMakesMove() {
        Ui ui;
        auto* input = ui.window.findChild<QLineEdit*>("boardSize");
        const auto* winLength = ui.window.findChild<QLabel*>("winLength");
        auto* start = ui.button("newGame");
        QVERIFY(input && winLength && start && ui.board);
        QCOMPARE(ui.window.findChildren<QLineEdit*>().size(), 1);
        QVERIFY(!ui.binding.controller());

        input->clear();
        QVERIFY(!start->isEnabled());
        QTest::keyClicks(input, "5");
        QCOMPARE(winLength->text(), QStringLiteral("В ряд для победы: 4"));

        QTest::mouseClick(start, Qt::LeftButton);
        const auto* controller = ui.binding.controller();
        QVERIFY(controller);
        QCOMPARE(controller->board().size(), 5);
        QVERIFY(controller->board().isEmpty(2, 2));
        QCOMPARE(ui.status(), QStringLiteral("ХОД: X"));
        QTest::mouseClick(ui.board, Qt::LeftButton, Qt::NoModifier, ui.board->rect().center());
        QCOMPARE(controller->board().get(2, 2), Cell::X);
        QCOMPARE(ui.board->displayedCell(2, 2), Cell::X);
        QCOMPARE(ui.status(), QStringLiteral("ХОД: O"));
    }


    void botModeUpdatesBoardFromSession() {
        Ui ui;
        auto* bot = ui.window.findChild<QRadioButton*>("botMode");
        QVERIFY(bot && ui.board);
        QTest::mouseClick(bot, Qt::LeftButton, Qt::NoModifier, QPoint(8, bot->height() / 2));
        QVERIFY(bot->isChecked());
        QVERIFY(ui.clickButton("newGame"));
        ui.clickCell(3, 1, 1);

        // Ход человека отображается сразу.
        QCOMPARE(ui.board->displayedCell(1, 1), Cell::X);

        // Ждём завершения асинхронного хода бота.
        QTRY_COMPARE_WITH_TIMEOUT(
            ui.binding.controller()->currentPlayer(),
            Cell::X, 5000);

        const auto cells = ui.binding.controller()->board().cells();
        QCOMPARE(std::count(cells.begin(), cells.end(), Cell::X), 1);
        QCOMPARE(std::count(cells.begin(), cells.end(), Cell::O), 1);
        const int reply = std::find(cells.begin(), cells.end(), Cell::O) - cells.begin();
        QCOMPARE(ui.board->displayedCell(reply / 3, reply % 3), Cell::O);
        QCOMPARE(ui.status(), QStringLiteral("ХОД: X"));
    }


    void undoAndRestartButtonsUpdateBoard() {
        Ui ui;
        QVERIFY(ui.board && ui.clickButton("newGame"));
        ui.clickCell(3, 0, 0);
        ui.clickCell(3, 1, 1);
        QVERIFY(ui.clickButton("undoMove"));
        const auto* controller = ui.binding.controller();
        QCOMPARE(controller->board().get(1, 1), Cell::Empty);
        QCOMPARE(ui.board->displayedCell(1, 1), Cell::Empty);
        QCOMPARE(ui.board->displayedCell(0, 0), Cell::X);
        QCOMPARE(ui.status(), QStringLiteral("ХОД: O"));
        QVERIFY(ui.clickButton("restartGame"));
        QCOMPARE(controller->board().get(0, 0), Cell::Empty);
        QCOMPARE(ui.board->displayedCell(0, 0), Cell::Empty);
        QCOMPARE(ui.status(), QStringLiteral("ХОД: X"));
    }

    void winnerFromTeamRulesIsDisplayed() {
        Ui ui;
        auto* input = ui.window.findChild<QLineEdit*>("boardSize");
        QVERIFY(input && ui.board);
        input->setText("5");
        QVERIFY(ui.clickButton("newGame"));
        for (int col = 0; col < 3; ++col) {
            ui.clickCell(5, 0, col);
            ui.clickCell(5, 1, col);
        }
        QVERIFY(!ui.binding.controller()->isGameOver());
        QCOMPARE(ui.status(), QStringLiteral("ХОД: X"));
        ui.clickCell(5, 0, 3);
        QVERIFY(ui.binding.controller()->isGameOver());
        QVERIFY(ui.binding.controller()->winner() == Cell::X);
        QCOMPARE(ui.status(), QStringLiteral("ПОБЕДИЛ: X"));
        QVERIFY(!ui.board->isEnabled());
    }

    void drawFromTeamRulesIsDisplayed() {
        Ui ui;
        QVERIFY(ui.board && ui.clickButton("newGame"));
        const Position moves[] = {{0, 0}, {0, 1}, {0, 2}, {1, 1}, {1, 0},
                                  {1, 2}, {2, 1}, {2, 0}, {2, 2}};
        for (const auto& move : moves) {
            ui.clickCell(3, move.row, move.col);
        }
        QVERIFY(ui.binding.controller()->isGameOver());
        QVERIFY(!ui.binding.controller()->winner());
        QCOMPARE(ui.status(), QStringLiteral("НИЧЬЯ"));
        QVERIFY(!ui.board->isEnabled());
    }

    void networkMoveAndRemoteReplyReachGui() {
        HostedGame host({"Classic", 3, 3, false}, HostSide::O);
        host.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
        QVERIFY2(host.start(QStringLiteral("Проверка хода"), 0), qPrintable(host.errorString()));
        Ui ui;
        QVERIFY(ui.board);
        ui.joinLocalhost(host.port());
        QTRY_COMPARE_WITH_TIMEOUT(ui.status(), QStringLiteral("ХОД: X"), 3000);
        ui.clickCell(3, 1, 1);
        QTRY_COMPARE_WITH_TIMEOUT(ui.board->displayedCell(1, 1), Cell::X, 3000);
        QCOMPARE(host.controller()->board().get(1, 1), Cell::X);
        QCOMPARE(ui.status(), QStringLiteral("ХОД: O"));
        QVERIFY(host.controller()->makeHumanMove({0, 0}));
        QTRY_COMPARE_WITH_TIMEOUT(ui.board->displayedCell(0, 0), Cell::O, 3000);
        QCOMPARE(ui.status(), QStringLiteral("ХОД: X"));
    }

    void networkRefusalIsDisplayed() {
        HostedGame host({"Classic", 3, 3, false}, HostSide::O);
        host.setAnnouncementTargets({QHostAddress(QHostAddress::LocalHost)});
        QVERIFY2(host.start(QStringLiteral("Проверка отказа"), 0), qPrintable(host.errorString()));
        Ui firstClient;
        firstClient.joinLocalhost(host.port());
        QTRY_COMPARE_WITH_TIMEOUT(firstClient.status(), QStringLiteral("ХОД: X"), 3000);
        Ui ui;
        QVERIFY(ui.board);
        ui.joinLocalhost(host.port());
        const auto expected = QStringLiteral("ОШИБКА: another player is already connected");
        QTRY_COMPARE_WITH_TIMEOUT(ui.status(), expected, 3000);
        QVERIFY(!ui.board->isEnabled());
        firstClient.clickCell(3, 1, 1);
        QTRY_COMPARE_WITH_TIMEOUT(host.controller()->board().get(1, 1), Cell::X, 3000);
    }

};

QTEST_MAIN(GuiSessionTest)
#include "gui_session_test.moc"
