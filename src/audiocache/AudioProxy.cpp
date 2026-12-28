// SPDX-FileCopyrightText: 2026 Arthur Celestino
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AudioProxy.h"

#include <QFile>
#include <QHash>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace DarkMusic
{

static constexpr int MaxEntries = 8;
static constexpr int MaxRequestBytes = 16 * 1024;
static constexpr int MaxResumes = 5; // in a row, without receiving anything
static constexpr int ResumeDelayMs = 1'000;
static constexpr int StallTimeoutMs = 15'000;
// Players drop the connection to seek and come back at once. Nobody coming back
// means the track was skipped: do not spend data on the rest.
static constexpr int AbandonedAfterMs = 5'000;
static constexpr qint64 SocketBufferBytes = 256 * 1024;
// Other apps on the device can connect too. A player opens a few connections,
// and sends its request at once.
static constexpr int MaxConnections = 32;
static constexpr int RequestTimeoutMs = 10'000;

struct Client {
    QPointer<QTcpSocket> socket;
    bool headOnly = false;
    bool ranged = false;
    bool answered = false;
    qint64 next = 0;
    qint64 last = -1; //!< -1: to the end
};

struct Entry {
    AudioProxy::Source source;
    QFile file;
    qint64 received = 0;
    qint64 total = -1; //!< unknown until the server answers
    bool complete = false;
    int resumes = 0;
    bool resuming = false;
    quint64 abandoned = 0; //!< counts disconnections: only the last one's timer counts
    QPointer<QNetworkReply> reply;
    QList<std::shared_ptr<Client>> clients;
};

using EntryPtr = std::shared_ptr<Entry>;

class AudioProxyWorker : public QObject
{
public:
    explicit AudioProxyWorker(AudioProxy *proxy)
        : m_proxy(proxy)
    {
    }

    ~AudioProxyWorker() override
    {
        const QStringList ids = m_order;
        for (const QString &id : ids) {
            drop(id);
        }
    }

    quint16 listen(const QString &token)
    {
        m_token = token;
        m_network = new QNetworkAccessManager(this);
        m_server = new QTcpServer(this);
        connect(m_server, &QTcpServer::newConnection, this, [this] {
            while (QTcpSocket *socket = m_server->nextPendingConnection()) {
                accept(socket);
            }
        });
        return m_server->listen(QHostAddress::LocalHost) ? m_server->serverPort() : 0;
    }

    void publish(const AudioProxy::Source &source)
    {
        // Still downloading, e.g. "previous" and "next" again: carry on.
        if (const EntryPtr entry = m_entries.value(source.id); entry && !entry->complete) {
            entry->source.url = source.url;
            m_order.removeOne(source.id);
            m_order.append(source.id);
            return;
        }
        drop(source.id);
        auto entry = std::make_shared<Entry>();
        entry->source = source;
        m_entries.insert(source.id, entry);
        m_order.append(source.id);

        for (qsizetype i = 0; m_order.size() > MaxEntries && i < m_order.size();) {
            const EntryPtr old = m_entries.value(m_order.at(i));
            if (old->clients.isEmpty() && !old->reply && old != entry) {
                drop(QString(m_order.at(i)));
            } else {
                ++i;
            }
        }
    }

    void drop(const QString &id)
    {
        const EntryPtr entry = m_entries.take(id);
        m_order.removeOne(id);
        if (entry && !entry->complete) {
            fail(entry);
        }
    }

private:
    void accept(QTcpSocket *socket)
    {
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        if (m_connections >= MaxConnections) {
            socket->abort();
            return;
        }
        ++m_connections;
        connect(socket, &QObject::destroyed, this, [this] {
            --m_connections;
        });
        auto request = std::make_shared<QByteArray>();
        QTimer::singleShot(RequestTimeoutMs, socket, [socket, request] {
            if (!request->endsWith("\r\n\r\n")) {
                socket->abort();
            }
        });
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, request] {
            if (request->endsWith("\r\n\r\n")) {
                return; // one request per connection
            }
            request->append(socket->readAll());
            if (request->contains("\r\n\r\n")) {
                const QByteArray head = request->first(request->indexOf("\r\n\r\n"));
                *request = "\r\n\r\n";
                handle(socket, head);
            } else if (request->size() > MaxRequestBytes) {
                socket->abort();
            }
        });
    }

    static void refuse(QTcpSocket *socket, const QByteArray &status, const QByteArray &headers = {})
    {
        if (socket) {
            socket->write("HTTP/1.1 " + status + "\r\nContent-Length: 0\r\nConnection: close\r\n" + headers + "\r\n");
            socket->disconnectFromHost();
        }
    }

    void handle(QTcpSocket *socket, const QByteArray &head)
    {
        const QList<QByteArray> lines = head.split('\n');
        const QList<QByteArray> start = lines.first().trimmed().split(' ');
        if (start.size() != 3 || (start[0] != "GET" && start[0] != "HEAD")) {
            refuse(socket, "405 Method Not Allowed");
            return;
        }
        // Other apps can reach this port too; only we know the token.
        const QString prefix = u'/' + m_token + u'/';
        const QString path = QString::fromLatin1(start[1]);
        const EntryPtr entry = path.startsWith(prefix) ? m_entries.value(path.sliced(prefix.size())) : nullptr;
        if (!entry) {
            refuse(socket, "404 Not Found");
            return;
        }

        auto client = std::make_shared<Client>();
        client->socket = socket;
        client->headOnly = start[0] == "HEAD";
        static const QRegularExpression range(u"^range:\\s*bytes=(\\d+)-(\\d*)\\s*$"_s, QRegularExpression::CaseInsensitiveOption);
        for (const QByteArray &line : lines) {
            if (const auto match = range.match(QString::fromLatin1(line.trimmed())); match.hasMatch()) {
                client->ranged = true;
                client->next = match.captured(1).toLongLong();
                client->last = match.captured(2).isEmpty() ? -1 : match.captured(2).toLongLong();
            }
        }
        entry->clients.append(client);
        connect(socket, &QTcpSocket::bytesWritten, this, [this, entry, client] {
            serve(entry, client);
        });
        connect(socket, &QTcpSocket::disconnected, this, [this, entry, client] {
            entry->clients.removeOne(client);
            abandonLater(entry);
        });
        if (!entry->complete && !entry->reply && !entry->resuming) {
            download(entry);
        }
        serve(entry, client);
    }

    void serve(const EntryPtr &entry, const std::shared_ptr<Client> &client)
    {
        QTcpSocket *socket = client->socket;
        if (!socket || socket->state() != QAbstractSocket::ConnectedState || entry->total < 0) {
            return;
        }
        if (!client->answered) {
            client->answered = true;
            const QByteArray total = QByteArray::number(entry->total);
            if (client->next >= entry->total) {
                refuse(socket, "416 Range Not Satisfiable", "Content-Range: bytes */" + total + "\r\n");
                return;
            }
            client->last = client->last < 0 ? entry->total - 1 : std::min(client->last, entry->total - 1);
            QByteArray headers = client->ranged ? "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " + QByteArray::number(client->next) + '-'
                    + QByteArray::number(client->last) + '/' + total + "\r\n"
                                                : QByteArray("HTTP/1.1 200 OK\r\n");
            headers += "Content-Type: " + entry->source.mimeType.section(u';', 0, 0).toLatin1()
                + "\r\nContent-Length: " + QByteArray::number(std::max<qint64>(0, client->last - client->next + 1))
                + "\r\nAccept-Ranges: bytes\r\nConnection: close\r\n\r\n";
            socket->write(headers);
            if (client->headOnly) {
                client->next = client->last + 1;
            }
        }
        while (client->next <= client->last && client->next < entry->received && socket->bytesToWrite() < SocketBufferBytes) {
            const qint64 size = std::min({SocketBufferBytes, client->last + 1 - client->next, entry->received - client->next});
            entry->file.seek(client->next);
            const QByteArray data = entry->file.read(size);
            if (data.isEmpty()) {
                socket->abort();
                return;
            }
            client->next += data.size();
            socket->write(data);
        }
        if (client->next > client->last) {
            socket->disconnectFromHost(); // sends what is left first
        }
    }

    void serveAll(const EntryPtr &entry)
    {
        const auto clients = entry->clients; // serving may end a connection
        for (const auto &client : clients) {
            serve(entry, client);
        }
    }

    void download(const EntryPtr &entry)
    {
        if (!entry->file.isOpen()) {
            entry->file.setFileName(entry->source.partialPath);
            if (!entry->file.open(QIODevice::ReadWrite | QIODevice::Truncate)) {
                fail(entry);
                return;
            }
        }
        QNetworkRequest request(entry->source.url);
        request.setTransferTimeout(StallTimeoutMs);
        request.setRawHeader("Range", "bytes=" + QByteArray::number(entry->received) + '-');
        request.setRawHeader("Accept-Encoding", "identity");
        QNetworkReply *reply = m_network->get(request);
        entry->reply = reply;
        connect(reply, &QNetworkReply::metaDataChanged, this, [this, entry, reply] {
            if (entry->reply == reply && !readHeaders(entry, reply)) {
                fail(entry);
            }
        });
        connect(reply, &QNetworkReply::readyRead, this, [this, entry, reply] {
            receive(entry, reply);
        });
        connect(reply, &QNetworkReply::finished, this, [this, entry, reply] {
            reply->deleteLater();
            if (entry->reply == reply) {
                receive(entry, reply);
            }
            if (entry->reply == reply) { // receive() may have given up
                entry->reply = nullptr;
                finish(entry, reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt());
            }
        });
    }

    // False if the answer does not continue the file.
    static bool readHeaders(const EntryPtr &entry, QNetworkReply *reply)
    {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 206) {
            static const QRegularExpression pattern(u"^bytes (\\d+)-\\d+/(\\d+)$"_s);
            const auto match = pattern.match(QString::fromLatin1(reply->rawHeader("Content-Range")));
            if (!match.hasMatch() || match.captured(1).toLongLong() != entry->received) {
                return false;
            }
            const qint64 total = match.captured(2).toLongLong();
            if (entry->total >= 0 && entry->total != total) {
                return false; // another file than the one we have the start of
            }
            entry->total = total;
        } else if (status == 200) {
            const qint64 total = reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
            if (total <= 0 || entry->received > 0) {
                return false;
            }
            entry->total = total;
        }
        return true; // redirects and errors: finished() decides
    }

    void receive(const EntryPtr &entry, QNetworkReply *reply)
    {
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (entry->reply != reply || (status != 200 && status != 206)) {
            return;
        }
        const QByteArray data = reply->readAll();
        if (data.isEmpty()) {
            return;
        }
        entry->file.seek(entry->received);
        if (entry->file.write(data) != data.size() || !entry->file.flush()) {
            fail(entry);
            return;
        }
        entry->received += data.size();
        entry->resumes = 0;
        serveAll(entry);
    }

    void finish(const EntryPtr &entry, int status)
    {
        if (entry->total > 0 && entry->received == entry->total) {
            entry->complete = true;
            // Open files follow the rename, so clients can go on reading.
            QFile::remove(entry->source.path);
            if (QFile::rename(entry->source.partialPath, entry->source.path)) {
                Q_EMIT m_proxy->downloaded(entry->source.id);
            }
            serveAll(entry);
            return;
        }
        if (status >= 400 || entry->resumes >= MaxResumes) {
            fail(entry);
            return;
        }
        ++entry->resumes;
        entry->resuming = true;
        QTimer::singleShot(ResumeDelayMs, this, [this, entry] {
            if (std::exchange(entry->resuming, false)) {
                download(entry);
            }
        });
    }

    // Back to the state before the first request.
    static void reset(const EntryPtr &entry)
    {
        if (QNetworkReply *reply = entry->reply) {
            entry->reply = nullptr;
            reply->abort();
        }
        if (!entry->complete && entry->file.isOpen()) {
            entry->file.close();
            entry->file.remove();
        }
        if (!entry->complete) {
            entry->received = 0;
            entry->total = -1;
        }
        entry->resuming = false;
        entry->resumes = 0;
    }

    // The player sees an error, and asks for a new URL.
    void fail(const EntryPtr &entry)
    {
        const auto clients = entry->clients;
        reset(entry);
        for (const auto &client : clients) {
            if (!client->answered) {
                client->answered = true;
                client->next = client->last + 1;
                refuse(client->socket, "502 Bad Gateway");
            } else if (client->socket) {
                client->socket->abort();
            }
        }
    }

    void abandonLater(const EntryPtr &entry)
    {
        if (entry->complete || !entry->clients.isEmpty()) {
            return;
        }
        QTimer::singleShot(AbandonedAfterMs, this, [entry, abandoned = ++entry->abandoned] {
            if (abandoned == entry->abandoned && !entry->complete && entry->clients.isEmpty()) {
                reset(entry);
            }
        });
    }

    AudioProxy *m_proxy;
    QString m_token;
    QNetworkAccessManager *m_network = nullptr;
    QTcpServer *m_server = nullptr;
    int m_connections = 0;
    QHash<QString, EntryPtr> m_entries;
    QStringList m_order; //!< least recently published first
};

AudioProxy::AudioProxy(QObject *parent)
    : QObject(parent)
    , m_worker(new AudioProxyWorker(this))
{
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    m_thread.setObjectName(u"AudioProxy"_s);
    m_thread.start();

    const QString token = QString::number(QRandomGenerator::system()->generate64(), 36) + QString::number(QRandomGenerator::system()->generate64(), 36);
    quint16 port = 0;
    QMetaObject::invokeMethod(
        m_worker,
        [this, token] {
            return m_worker->listen(token);
        },
        Qt::BlockingQueuedConnection,
        &port);
    if (port != 0) {
        m_base = u"http://127.0.0.1:%1/%2/"_s.arg(port).arg(token);
    }
}

AudioProxy::~AudioProxy()
{
    m_thread.quit();
    m_thread.wait();
}

QUrl AudioProxy::publish(const Source &source)
{
    if (m_base.isEmpty()) {
        return {};
    }
    // Waits, so that the URL works as soon as it is returned. The worker never
    // waits for this thread.
    QMetaObject::invokeMethod(
        m_worker,
        [this, source] {
            m_worker->publish(source);
        },
        Qt::BlockingQueuedConnection);
    return QUrl(QString(m_base + source.id));
}

void AudioProxy::forget(const QString &id)
{
    QMetaObject::invokeMethod(
        m_worker,
        [this, id] {
            m_worker->drop(id);
        },
        Qt::BlockingQueuedConnection);
}

} // namespace DarkMusic
