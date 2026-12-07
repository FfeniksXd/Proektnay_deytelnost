#include "networkdialog.h"
#include "NetworkHost.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {
QSpinBox* portInput(QWidget* parent, const char* name) {
    auto* input = new QSpinBox(parent);
    input->setObjectName(name);
    input->setRange(1, 65535);
    input->setValue(45454);
    return input;
}
}

NetworkDialog::NetworkDialog(int boardSize, quint16 hostedPort, GuiBackend& backend, QWidget* parent)
    : QDialog(parent), hostedPort_(hostedPort),
      localAddresses_(hostedPort ? backend.localAddresses() : QStringList{}),
      backend_(backend), catalog_(backend.makeCatalog()) {
    setObjectName("terminal");
    setWindowTitle(tr("Игра по сети"));
    auto* layout = new QVBoxLayout(this);
    auto* tabs = new QTabWidget(this);
    tabs->setObjectName("networkTabs");
    tabs->addTab(createHostPage(boardSize), tr("Создание партии"));
    auto* joinPage = createJoinPage();
    tabs->addTab(joinPage, tr("Подключение"));
    layout->addWidget(tabs);

    auto* cancel = new QPushButton(tr("Закрыть"), this);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    layout->addWidget(cancel, 0, Qt::AlignRight);

    catalog_->setOnChanged([this] { refreshGames(); });
    connect(tabs, &QTabWidget::currentChanged, this, [this, tabs, joinPage] {
        if (tabs->currentWidget() != joinPage) {
            catalog_->stop();
        } else if (catalog_->start()) {
            gameSearch_->setEnabled(true);
            refreshGames();
        } else {
            gameSearch_->setEnabled(false);
            searchStatus_->setText(tr("Поиск недоступен. %1").arg(catalog_->errorString()));
        }
    });
    resize(535, 440);
}

QWidget* NetworkDialog::createHostPage(int boardSize) {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* form = new QFormLayout;
    name_ = new QLineEdit(tr("Крестики-нолики"), page);
    name_->setObjectName("networkGameName");
    side_ = new QComboBox(page);
    side_->setObjectName("networkHostSide");
    side_->addItem(tr("Случайно"), static_cast<int>(HostSide::Random));
    side_->addItem(QStringLiteral("X"), static_cast<int>(HostSide::X));
    side_->addItem(QStringLiteral("O"), static_cast<int>(HostSide::O));
    hostPort_ = portInput(page, "networkHostPort");
    form->addRow(tr("Название партии"), name_);
    form->addRow(tr("За кого играть"), side_);
    form->addRow(tr("Порт"), hostPort_);
    layout->addLayout(form);

    auto* hint = new QLabel(page);
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* create = new QPushButton(tr("Создать игру"), page);
    create->setObjectName("hostNetworkGame");
    connect(create, &QPushButton::clicked, this, [this] { done(Create); });
    const auto updateCreate = [this, boardSize, hint, create] {
        const bool validName = backend_.validGameName(name_->text());
        create->setEnabled(boardSize > 0 && validName);
        hint->setText(boardSize == 0 ? tr("Укажите размер поля в главном окне")
                     : !validName ? tr("Введите название длиной от 1 до 32 символов")
                                  : tr("Поле %1 × %1").arg(boardSize));
    };
    connect(name_, &QLineEdit::textChanged, this, updateCreate);
    updateCreate();
    layout->addWidget(create);
    layout->addStretch();
    return page;
}

QWidget* NetworkDialog::createJoinPage() {
    auto* page = new QWidget;
    auto* layout = new QVBoxLayout(page);
    auto* searchForm = new QFormLayout;
    gameSearch_ = new QLineEdit(page);
    gameSearch_->setObjectName("lanGameSearch");
    gameSearch_->setPlaceholderText(tr("Часть названия партии"));
    gameSearch_->setClearButtonEnabled(true);
    searchForm->addRow(tr("Поиск по названию"), gameSearch_);
    layout->addLayout(searchForm);

    searchStatus_ = new QLabel(tr("Поиск игр в локальной сети…"), page);
    searchStatus_->setTextFormat(Qt::PlainText);
    searchStatus_->setWordWrap(true);
    layout->addWidget(searchStatus_);
    games_ = new QListWidget(page);
    games_->setObjectName("lanGames");
    games_->setAccessibleName(tr("Доступные партии в локальной сети"));
    layout->addWidget(games_, 1);
    connect(gameSearch_, &QLineEdit::textChanged, this, &NetworkDialog::refreshGames);

    auto* form = new QFormLayout;
    address_ = new QLineEdit(page);
    address_->setObjectName("networkAddress");
    address_->setPlaceholderText(tr("IP или имя компьютера"));
    joinPort_ = portInput(page, "networkPort");
    form->addRow(tr("Адрес соперника"), address_);
    form->addRow(tr("Порт"), joinPort_);
    layout->addLayout(form);

    auto* ownGameHint = new QLabel(tr("Эта партия уже открыта в текущем окне."), page);
    ownGameHint->hide();
    layout->addWidget(ownGameHint);
    auto* join = new QPushButton(tr("Подключиться"), page);
    join->setObjectName("joinNetworkGame");
    join->setEnabled(false);
    const auto updateJoin = [this, join, ownGameHint] {
        const QString address = address_->text().trimmed();
        const bool ownGame = isOwnGame(address, joinPort_->value());
        join->setEnabled(!address.isEmpty() && !ownGame);
        ownGameHint->setVisible(ownGame);
    };
    connect(address_, &QLineEdit::textChanged, this, updateJoin);
    connect(joinPort_, &QSpinBox::valueChanged, this, updateJoin);
    connect(games_, &QListWidget::itemActivated, this, [join] { join->click(); });
    connect(games_, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        if (item) {
            address_->setText(item->data(Qt::UserRole).toString());
            joinPort_->setValue(item->data(Qt::UserRole + 1).toInt());
        }
    });
    connect(join, &QPushButton::clicked, this, [this] { done(Join); });
    layout->addWidget(join);
    return page;
}

void NetworkDialog::refreshGames() {
    const auto* selected = games_->currentItem();
    const QString currentAddress = address_->text().trimmed();
    const int currentPort = joinPort_->value();
    const bool usingSelection = selected && selected->data(Qt::UserRole).toString() == currentAddress
        && selected->data(Qt::UserRole + 1).toInt() == currentPort;
    const QString query = gameSearch_->text().trimmed();

    games_->clear();
    for (const auto& game : catalog_->findByName(query.toStdString())) {
        const auto address = QString::fromStdString(game.address);
        if (!game.open || isOwnGame(address, game.port)) {
            continue;
        }
        auto* item = new QListWidgetItem(
            tr("%1 · %2 × %2").arg(QString::fromStdString(game.name)).arg(game.boardSize), games_);
        item->setToolTip(tr("%1, порт %2").arg(address).arg(game.port));
        item->setData(Qt::UserRole, address);
        item->setData(Qt::UserRole + 1, game.port);
        if (usingSelection && address == currentAddress && game.port == currentPort) {
            games_->setCurrentItem(item);
        }
    }
    if (usingSelection && !games_->currentItem()) {
        address_->clear();
    }

    if (games_->count() > 0) {
        searchStatus_->setText(tr("Выберите игру из списка"));
    } else {
        searchStatus_->setText(query.isEmpty() ? tr("Поиск игр в локальной сети…")
                                              : tr("Партии с таким названием не найдены"));
    }
}

bool NetworkDialog::isOwnGame(const QString& address, int port) const {
    return hostedPort_ != 0 && port == hostedPort_
        && (address.compare(QStringLiteral("localhost"), Qt::CaseInsensitive) == 0
            || QHostAddress(address).isLoopback() || localAddresses_.contains(address));
}

QString NetworkDialog::gameName() const { return name_->text().trimmed(); }
HostSide NetworkDialog::hostSide() const { return static_cast<HostSide>(side_->currentData().toInt()); }
quint16 NetworkDialog::hostPort() const { return static_cast<quint16>(hostPort_->value()); }
QString NetworkDialog::address() const { return address_->text().trimmed(); }
quint16 NetworkDialog::joinPort() const { return static_cast<quint16>(joinPort_->value()); }
