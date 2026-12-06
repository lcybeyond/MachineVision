// HttpConnection.h
// 通用 HTTP/REST 客户端：MES/WMS/REST API、HTTP 网关设备。
#ifndef HTTPCONNECTION_H
#define HTTPCONNECTION_H

#include "AbstractConnection.h"
#include <QtQml/qqmlregistration.h>
#include <QVariant>

class QNetworkAccessManager;
class QNetworkReply;

class HttpConnection : public AbstractConnection
{
    Q_OBJECT
    Q_PROPERTY(QString baseUrl READ baseUrl WRITE setBaseUrl NOTIFY baseUrlChanged)
    Q_PROPERTY(int timeoutMs READ timeoutMs WRITE setTimeoutMs NOTIFY timeoutMsChanged)
    QML_ELEMENT

public:
    explicit HttpConnection(QObject *parent = nullptr);

    QString baseUrl() const { return m_baseUrl; }
    void setBaseUrl(const QString &url);
    int timeoutMs() const { return m_timeoutMs; }
    void setTimeoutMs(int ms);

    bool connected() const override;
    QString statusText() const override;
    QString connectionType() const override { return QStringLiteral("http"); }

    void connect() override;
    void disconnect() override;

    // GET / POST JSON；响应通过 responseReceived(status, body) 返回
    Q_INVOKABLE void get(const QString &path);
    Q_INVOKABLE void postJson(const QString &path, const QString &jsonBody);
    Q_INVOKABLE void putJson(const QString &path, const QString &jsonBody);

signals:
    void baseUrlChanged();
    void timeoutMsChanged();
    void responseReceived(int statusCode, const QString &body);
    void operationFailed(const QString &error);

private:
    void setStatusText(const QString &text);
    void sendRequest(const QByteArray &verb, const QString &path, const QByteArray &body);
    QString resolvedUrl(const QString &path) const;

    QNetworkAccessManager *m_network{nullptr};
    QString m_baseUrl;
    int m_timeoutMs{5000};
    bool m_ready{false};
    QString m_statusText{QStringLiteral("未连接")};
};

#endif // HTTPCONNECTION_H
