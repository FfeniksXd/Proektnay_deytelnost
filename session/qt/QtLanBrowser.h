#pragma once
#include "GameDirectory.h"
#include <QString>
#include <QUdpSocket>

// Клиентская сторона поиска игр: слушает объявления в локальной сети (UDP) и пополняет
// каталог найденных игр. Мусор (не JSON, чужие сообщения, слишком длинные датаграммы)
// молча отбрасывается. Каталог должен жить дольше браузера.
//
// Слушает на всех IPv4-интерфейсах с общим доступом к порту, поэтому две копии программы на
// одном компьютере могут слушать одновременно. Свои собственные объявления тоже приходят
// (окну стоит отфильтровать игры со своего адреса, если не хочет показывать свою игру).
//
// Требует работающего цикла событий Qt.
class QtLanBrowser {
public:
    explicit QtLanBrowser(GameDirectory& directory);
    ~QtLanBrowser();
    QtLanBrowser(const QtLanBrowser&) = delete;
    QtLanBrowser& operator=(const QtLanBrowser&) = delete;

    // port == 0: система выберет свободный порт (узнать его можно через port()).
    // false = не удалось занять порт (см. errorString()).
    bool start(quint16 port = discovery::kDefaultPort);
    void stop();

    quint16 port() const;         // порт, который слушаем (0, если не слушаем)
    QString errorString() const;

private:
    void onReadyRead();

    GameDirectory& directory_;
    QUdpSocket socket_;
};