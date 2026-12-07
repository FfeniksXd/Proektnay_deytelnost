#pragma once

#include "Board.h"

#include <QWidget>
#include <vector>

class GameBoard;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;

class GameWindow : public QWidget {
    Q_OBJECT

public:
    explicit GameWindow(QWidget* parent = nullptr);

    void showPosition(int size, std::vector<Cell> cells);
    void showStatus(const QString& status);
    void setBoardInteractive(bool enabled);
    void setUndoAvailable(bool enabled);
    void setRestartAvailable(bool enabled);
    void setNetworkAvailable();
    void setContinueAvailable(bool enabled);
    void showLocalSettings(int size, bool againstBot, int difficulty, Cell humanSide);
    void showNetworkSide(const QString& side);

signals:
    void newGameRequested(int size, int winLength, bool againstBot, int difficulty, Cell humanSide);
    void networkGameRequested(int size, int winLength);
    void cellActivated(int row, int column);
    void continueGameRequested();
    void undoRequested();
    void restartRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    QWidget* createSettings();
    QWidget* createPlayArea();
    int boardSize() const;
    void updateSizePreview();
    void startNewGame();

    QLineEdit* sizeInput_ = nullptr;
    QLabel* winLengthLabel_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QLabel* networkSideLabel_ = nullptr;
    QRadioButton* twoPlayers_ = nullptr;
    QRadioButton* botMode_ = nullptr;
    QComboBox* botSide_ = nullptr;
    QComboBox* difficulty_ = nullptr;
    QPushButton* newGameButton_ = nullptr;
    QPushButton* continueButton_ = nullptr;
    QPushButton* networkButton_ = nullptr;
    QPushButton* undoButton_ = nullptr;
    QPushButton* restartButton_ = nullptr;
    GameBoard* board_ = nullptr;
    QWidget* scanlines_ = nullptr;
};
