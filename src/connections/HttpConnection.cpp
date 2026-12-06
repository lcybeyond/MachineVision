#include "HttpConnection.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>
#include <QUrl>

HttpConnection::HttpConnection(QObject *parent)
    : AbstractConnection(parent)
    , m_network(new QNetworkAccessManager(this))
{
    QObject::connect(m_network, &QNetworkAccessManager::finished, this,
                     [this](QNetworkReply *reply) {
        const int status = reply->attribute(
            QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray body = reply->readAll();
        if (status > 0 && reply->error() == QNetworkReply::NoError)
            emit responseReceived(status, QString::fromUtf8(body));
        else
            emit operationFailed(reply->errorString());
        reply->deleteLater();
    });
}

void HttpConnection::setBaseUrl(const QString &url)
{
    if (m_baseUrl == url)
        return;
    m_baseUrl = url;
    emit baseUrlChanged();
}

void HttpConnection::setTimeoutMs(int ms)
{
    if (m_timeoutMs == ms)
        return;
    m_timeoutMs = ms;
    emit timeoutMsChanged();
}

bool HttpConnection::connected() const { return m_ready; }
QString HttpConnection::statusText() const { return m_statusText; }

void HttpConnection::connect()
{
    const QUrl url(m_baseUrl);
    if (m_baseUrl.trimmed().isEmpty() || !url.isValid() || url.scheme().isEmpty()) {
        m_ready = false;
        setStatusText(QStringLiteral("HTTP 地址无效"));
        emit operationFailed(m_statusText);
        return;
    }
    m_ready = true;
    setStatusText(QStringLiteral("HTTP 就绪：%1").arg(m_baseUrl));
    emit connectedChanged();
}

void HttpConnection::disconnect()
{
    m_ready = false;
    setStatusText(QStringLiteral("未连接"));
    emit connectedChanged();
}

void HttpConnection::get(const QString &path)
{
    sendRequest("GET", path, {});
}

void HttpConnection::postJson(const QString &path, const QString &jsonBody)
{
    sendRequest("POST", path, jsonBody.toUtf8());
}

void HttpConnection::putJson(const QString &path, const QString &jsonBody)
{
    sendRequest("PUT", path, jsonBody.toUtf8());
}

QString HttpConnection::resolvedUrl(const QString &path) const
{
    if (path.startsWith(QLatin1String("http://"))
            || path.startsWith(QLatin1String("https://")))
        return path;
    QString base = m_baseUrl;
    if (!base.endsWith(QLatin1Char('/')) && !path.startsWith(QLatin1Char('/')))
        base += QLatin1Char('/');
    return base + path;
}

void HttpConnection::sendRequest(const QByteArray &verb, const QString &path,
                                 const QByteArray &body)
{
    if (!m_ready) {
        emit operationFailed(QStringLiteral("HTTP 连接未就绪"));
        return;
    }
    QNetworkRequest request(QUrl(resolvedUrl(path)));
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/json"));
    request.setTransferTimeout(m_timeoutMs);
    if (verb == "GET")
        m_network->get(request);
    else if (verb == "POST")
        m_network->post(request, body);
    else
        m_network->put(request, body);
}

void HttpConnection::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}
