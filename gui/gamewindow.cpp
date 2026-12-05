#include "gamewindow.h"
#include "gameboard.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QResizeEvent>
#include <QVBoxLayout>
#include <algorithm>
#include <utility>

namespace {
constexpr int minSide = 3;
constexpr int maxSide = 20;

int winLength(int size) {
    return std::clamp(size - 1, 3, 5);
}

class Scanlines : public QWidget {
public:
    explicit Scanlines(QWidget* parent) : QWidget(parent) {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void paintEvent(QPaintEvent*) override {
        QPainter painter(this);
        painter.setPen(QColor(0, 0, 0, 54));
        for (int y = 2; y < height(); y += 3) {
            painter.drawLine(0, y, width(), y);
        }
    }
};

const char theme[] = R"(
    QWidget#terminal { background: #060e09; }
    QWidget { color: #99f5a9; font-family: "Consolas", "DejaVu Sans Mono", monospace; }
    QWidget#masthead { border-bottom: 1px solid #3f995b; }
    QWidget#settings { border-right: 1px solid #3f995b; }
    QLabel { font-size: 16px; }
    QLabel#title { font-size: 25px; font-weight: bold; }
    QLabel#sectionTitle, QLabel#status { font-size: 19px; font-weight: bold; }
    QLabel#hint { color: #7fc98d; font-size: 14px; }
    QLineEdit, QPushButton, QComboBox {
        min-height: 27px;
        padding: 7px 10px;
        background: #08150d;
        border: 1px solid #4ba66a;
        border-radius: 0;
        font-size: 16px;
    }
    QLineEdit { selection-background-color: #68e18b; selection-color: #060e09; }
    QPushButton { font-weight: bold; }
    QPushButton:hover, QLineEdit:focus, QPushButton:focus, QComboBox:focus { border-color: #a1ffad; }
    QPushButton:hover, QPushButton:focus { background: #12301e; }
    QPushButton:pressed { background: #295b39; }
    QPushButton:disabled, QComboBox:disabled { color: #567b60; border-color: #334e3b; background: #09110c; }
    QComboBox QAbstractItemView {
        background: #08150d;
        color: #99f5a9;
        selection-background-color: #295b39;
        selection-color: #c5ffd0;
    }
    QRadioButton { spacing: 10px; font-size: 16px; padding: 3px 0; }
    QRadioButton::indicator {
        width: 14px;
        height: 14px;
        border: 1px solid #65cf83;
        border-radius: 0;
        background: #08150d;
    }
    QRadioButton::indicator:checked { background: #81ee99; }
    QRadioButton::indicator:hover, QRadioButton::indicator:focus { border-color: #c5ffd0; }
)";
}

GameWindow::GameWindow(QWidget* parent) : QWidget(parent) {
    setObjectName("terminal");
    setWindowTitle(tr("Крестики / нолики"));
    setStyleSheet(QString::fromLatin1(theme));

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* masthead = new QWidget(this);
    masthead->setObjectName("masthead");
    auto* mastheadLayout = new QHBoxLayout(masthead);
    mastheadLayout->setContentsMargins(24, 14, 24, 14);
    auto* title = new QLabel(tr("КРЕСТИКИ / НОЛИКИ"), masthead);
    title->setObjectName("title");
    mastheadLayout->addWidget(title);
    mastheadLayout->addStretch();
    mastheadLayout->addWidget(new QLabel("X / O", masthead));
    layout->addWidget(masthead);

    auto* content = new QHBoxLayout;
    content->setSpacing(0);
    content->addWidget(createSettings());
    content->addWidget(createPlayArea(), 1);
    layout->addLayout(content, 1);

    scanlines_ = new Scanlines(this);
    scanlines_->setGeometry(rect());
    scanlines_->raise();
    updateSizePreview();
    resize(960, 660);
}

QWidget* GameWindow::createSettings() {
    auto* sidebar = new QWidget(this);
    sidebar->setObjectName("settings");
    sidebar->setFixedWidth(300);
    auto* layout = new QVBoxLayout(sidebar);
    layout->setContentsMargins(24, 22, 24, 24);
    layout->setSpacing(12);

    auto* heading = new QLabel(tr("НАСТРОЙКИ"), sidebar);
    heading->setObjectName("sectionTitle");
    layout->addWidget(heading);
    layout->addSpacing(6);
    auto* sizeLabel = new QLabel(tr("Размер поля"), sidebar);
    sizeInput_ = new QLineEdit("3", sidebar);
    sizeInput_->setObjectName("boardSize");
    sizeInput_->setValidator(new QIntValidator(minSide, maxSide, sizeInput_));
    sizeInput_->setMaxLength(2);
    sizeInput_->setToolTip(tr("От %1 до %2 клеток на сторону").arg(minSide).arg(maxSide));
    sizeInput_->setAccessibleName(sizeLabel->text());
    sizeLabel->setBuddy(sizeInput_);
    layout->addWidget(sizeLabel);
    layout->addWidget(sizeInput_);
    connect(sizeInput_, &QLineEdit::textChanged, this, &GameWindow::updateSizePreview);
    winLengthLabel_ = new QLabel(sidebar);
    winLengthLabel_->setObjectName("winLength");
    layout->addWidget(winLengthLabel_);

    layout->addSpacing(8);
    layout->addWidget(new QLabel(tr("Режим игры"), sidebar));
    auto* twoPlayers = new QRadioButton(tr("Два игрока"), sidebar);
    twoPlayers->setChecked(true);
    botMode_ = new QRadioButton(tr("С ботом"), sidebar);
    botMode_->setObjectName("botMode");
    layout->addWidget(twoPlayers);
    layout->addWidget(botMode_);

    auto* difficultyLabel = new QLabel(tr("Сложность"), sidebar);
    difficulty_ = new QComboBox(sidebar);
    difficulty_->setObjectName("botDifficulty");
    difficulty_->addItem(tr("Легко"), 1);
    difficulty_->addItem(tr("Средне"), 2);
    difficulty_->addItem(tr("Сложно"), 3);
    difficulty_->setEnabled(botMode_->isChecked());
    difficultyLabel->setBuddy(difficulty_);
    connect(botMode_, &QRadioButton::toggled, difficulty_, &QComboBox::setEnabled);
    layout->addWidget(difficultyLabel);
    layout->addWidget(difficulty_);

    layout->addSpacing(12);
    newGameButton_ = new QPushButton(tr("НОВАЯ ИГРА"), sidebar);
    newGameButton_->setObjectName("newGame");
    auto* continueButton = new QPushButton(tr("ПРОДОЛЖИТЬ ИГРУ"), sidebar);
    continueButton->setEnabled(false);
    continueButton->setToolTip(tr("Нет сохранённой партии"));
    connect(newGameButton_, &QPushButton::clicked, this, &GameWindow::startNewGame);
    layout->addWidget(newGameButton_);
    layout->addWidget(continueButton);

    networkButton_ = new QPushButton(tr("ИГРА ПО СЕТИ"), sidebar);
    networkButton_->setObjectName("networkGame");
    networkButton_->setEnabled(false);
    networkButton_->setToolTip(tr("В этой сборке сетевой модуль недоступен"));
    connect(networkButton_, &QPushButton::clicked, this, &GameWindow::openNetworkDialog);
    layout->addWidget(networkButton_);
    layout->addStretch();
    return sidebar;
}

QWidget* GameWindow::createPlayArea() {
    auto* playArea = new QWidget(this);
    auto* layout = new QVBoxLayout(playArea);
    layout->setContentsMargins(26, 22, 26, 20);
    layout->setSpacing(14);

    statusLabel_ = new QLabel(tr("НАЧНИТЕ НОВУЮ ИГРУ"), playArea);
    statusLabel_->setObjectName("status");
    statusLabel_->setWordWrap(true);
    layout->addWidget(statusLabel_);
    networkSideLabel_ = new QLabel(playArea);
    networkSideLabel_->setObjectName("networkSide");
    networkSideLabel_->hide();
    layout->addWidget(networkSideLabel_);
    board_ = new GameBoard(playArea);
    connect(board_, &GameBoard::cellActivated, this, &GameWindow::cellActivated);
    layout->addWidget(board_, 1);

    auto* actions = new QHBoxLayout;
    undoButton_ = new QPushButton(tr("ОТМЕНИТЬ ХОД"), playArea);
    restartButton_ = new QPushButton(tr("ПЕРЕЗАПУСК"), playArea);
    undoButton_->setObjectName("undoMove");
    restartButton_->setObjectName("restartGame");
    undoButton_->setEnabled(false);
    restartButton_->setEnabled(false);
    connect(undoButton_, &QPushButton::clicked, this, &GameWindow::undoRequested);
    connect(restartButton_, &QPushButton::clicked, this, &GameWindow::restartRequested);
    actions->addStretch();
    actions->addWidget(undoButton_);
    actions->addWidget(restartButton_);
    actions->addStretch();
    layout->addLayout(actions);

    auto* hint = new QLabel(tr("↑ ↓ ← →  Выбор клетки     Enter  Ход"), playArea);
    hint->setObjectName("hint");
    hint->setAlignment(Qt::AlignCenter);
    layout->addWidget(hint);
    return playArea;
}

int GameWindow::boardSize() const {
    return sizeInput_->hasAcceptableInput() ? sizeInput_->text().toInt() : 0;
}

void GameWindow::updateSizePreview() {
    const int size = boardSize();
    winLengthLabel_->setText(tr("В ряд для победы: %1")
                                 .arg(size ? QString::number(winLength(size)) : QStringLiteral("—")));
    newGameButton_->setEnabled(size > 0);
}

void GameWindow::startNewGame() {
    const int size = boardSize();
    if (!size) {
        return;
    }
    board_->reset(size, size);
    showStatus(tr("ПОЛЕ ГОТОВО"));
    emit newGameRequested(size, winLength(size), botMode_->isChecked(), difficulty_->currentData().toInt());
    board_->setFocus();
}

void GameWindow::openNetworkDialog() {
    enum { Create = QDialog::Accepted + 1, Join };
    const int size = boardSize();
    QDialog dialog(this);
    dialog.setObjectName("terminal");
    dialog.setWindowTitle(tr("Игра по сети"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout;
    auto* address = new QLineEdit(&dialog);
    address->setObjectName("networkAddress");
    address->setPlaceholderText(tr("IP или имя компьютера"));
    auto* port = new QLineEdit(QStringLiteral("45454"), &dialog);
    port->setObjectName("networkPort");
    auto portLocale = QLocale::c();
    portLocale.setNumberOptions(QLocale::RejectGroupSeparator);
    auto* portValidator = new QIntValidator(1, 65535, port);
    portValidator->setLocale(portLocale);
    port->setValidator(portValidator);
    form->addRow(tr("Адрес соперника"), address);
    form->addRow(tr("Порт"), port);
    layout->addLayout(form);

    auto* buttons = new QDialogButtonBox(&dialog);
    auto* create = buttons->addButton(tr("Создать игру"), QDialogButtonBox::ActionRole);
    create->setObjectName("hostNetworkGame");
    auto* join = buttons->addButton(tr("Подключиться"), QDialogButtonBox::AcceptRole);
    join->setObjectName("joinNetworkGame");
    buttons->addButton(tr("Отмена"), QDialogButtonBox::RejectRole);
    layout->addWidget(buttons);

    if (!size) {
        create->setToolTip(tr("Для создания игры укажите размер поля в главном окне"));
    }
    const auto updateButtons = [=] {
        const bool validPort = port->hasAcceptableInput();
        create->setEnabled(size > 0 && validPort);
        join->setEnabled(validPort && !address->text().trimmed().isEmpty());
    };
    connect(address, &QLineEdit::textChanged, &dialog, updateButtons);
    connect(port, &QLineEdit::textChanged, &dialog, updateButtons);
    connect(create, &QPushButton::clicked, &dialog, [&dialog] { dialog.done(Create); });
    connect(join, &QPushButton::clicked, &dialog, [&dialog] { dialog.done(Join); });
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    updateButtons();
    address->setFocus();

    const int choice = dialog.exec();
    const auto portNumber = static_cast<quint16>(port->text().toUInt());
    if (choice == Create) {
        emit hostGameRequested(size, winLength(size), portNumber);
    } else if (choice == Join) {
        emit joinGameRequested(address->text().trimmed(), portNumber);
    }
}

void GameWindow::showPosition(int size, std::vector<Cell> cells) {
    board_->display(size, std::move(cells));
}

void GameWindow::showStatus(const QString& status) {
    statusLabel_->setText(status);
}

void GameWindow::setBoardInteractive(bool enabled) {
    board_->setEnabled(enabled);
}

void GameWindow::setUndoAvailable(bool enabled) {
    undoButton_->setEnabled(enabled);
}

void GameWindow::setRestartAvailable(bool enabled) {
    restartButton_->setEnabled(enabled);
}

void GameWindow::setNetworkAvailable() {
    networkButton_->setEnabled(true);
    networkButton_->setToolTip(QString());
}

void GameWindow::showNetworkSide(const QString& side) {
    networkSideLabel_->setText(side.isEmpty() ? QString() : tr("Вы играете за %1").arg(side));
    networkSideLabel_->setVisible(!side.isEmpty());
}

void GameWindow::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (scanlines_) {
        scanlines_->setGeometry(rect());
    }
}
