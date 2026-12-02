#include "QtLanBrowser.h"
#include <QHostAddress>
#include <QNetworkDatagram>
#include <string>

namespace {

// Адрес отправителя в обычном виде (IPv4-адреса, пришедшие как «::ffff:a.b.c.d», приводим к a.b.c.d)
QString addressText(const QHostAddress& address) {
    bool ok = false;
    const quint32 v4 = address.toIPv4Address(&ok);
    return ok ? QHostAddress(v4).toString() : address.toString();
}

} // namespace

QtLanBrowser::QtLanBrowser(GameDirectory& directory) : directory_(directory) {
    QObject::connect(&socket_, &QUdpSocket::readyRead, &socket_, [this] { onReadyRead(); });
}

QtLanBrowser::~QtLanBrowser() {
    socket_.close();
}

bool QtLanBrowser::start(quint16 port) {
    socket_.close();
    return socket_.bind(QHostAddress::AnyIPv4, port,
                        QAbstractSocket::ShareAddress | QAbstractSocket::ReuseAddressHint);
}

void QtLanBrowser::stop() {
    socket_.close();
}

quint16 QtLanBrowser::port() const {
    return socket_.localPort();
}

QString QtLanBrowser::errorString() const {
    return socket_.errorString();
}

void QtLanBrowser::onReadyRead() {
    while (socket_.hasPendingDatagrams()) {
        const QNetworkDatagram datagram = socket_.receiveDatagram();
        if (!datagram.isValid()) continue;

        const QByteArray data = datagram.data();
        const discovery::DecodeResult result = discovery::decode(
            std::string(data.constData(), static_cast<std::size_t>(data.size())));
        if (!result.announcement) continue;   // не наше объявление или мусор

        directory_.onAnnouncement(addressText(datagram.senderAddress()).toStdString(),
                                  *result.announcement);
    }
}