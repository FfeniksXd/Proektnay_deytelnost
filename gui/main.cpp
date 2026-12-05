#include "gamewindow.h"
#ifdef TICTACTOE_WITH_SESSION
#include "sessionbinding.h"
#endif

#include <QApplication>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    GameWindow window;
#ifdef TICTACTOE_WITH_SESSION
    SessionBinding binding(window);
#endif
    window.show();
    return app.exec();
}
