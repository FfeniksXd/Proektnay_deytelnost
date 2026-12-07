#pragma once

#include "guibackend.h"

#include <QDialog>
#include <QStringList>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QSpinBox;
enum class HostSide;

class NetworkDialog : public QDialog {
public:
    enum Result { Create = QDialog::Accepted + 1, Join };

    NetworkDialog(int boardSize, quint16 hostedPort, GuiBackend& backend, QWidget* parent);

    QString gameName() const;
    HostSide hostSide() const;
    quint16 hostPort() const;
    QString address() const;
    quint16 joinPort() const;

private:
    QWidget* createHostPage(int boardSize);
    QWidget* createJoinPage();
    void refreshGames();
    bool isOwnGame(const QString& address, int port) const;

    quint16 hostedPort_;
    QStringList localAddresses_;
    QLineEdit* name_ = nullptr;
    QComboBox* side_ = nullptr;
    QSpinBox* hostPort_ = nullptr;
    QLineEdit* address_ = nullptr;
    QSpinBox* joinPort_ = nullptr;
    QLineEdit* gameSearch_ = nullptr;
    QListWidget* games_ = nullptr;
    QLabel* searchStatus_ = nullptr;
    GuiBackend& backend_;
    std::unique_ptr<GuiCatalog> catalog_;
};
