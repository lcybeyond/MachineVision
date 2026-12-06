#ifndef LOGGER_H
#define LOGGER_H

// Logger — 应用程序日志管理器
// QML 单例，负责收集、存储和分发应用程序运行日志。
// 提供日志追加、清空和状态设置功能，日志内容变化时通知界面更新。

#include <QObject>
#include <QDate>
#include <QFile>
#include <QStringList>
#include <QMutex>
#include <QtQml/qqmlregistration.h>
#include <QJSEngine>
#include <QQmlEngine>

class Logger : public QObject
{
    Q_OBJECT
    // text: 当前完整的日志文本内容，日志变更时发出通知
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    // statusText: 当前状态栏文本，状态更新时发出通知
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    // statusLevel: 状态级别（info/warning/error/critical），驱动状态栏颜色
    Q_PROPERTY(QString statusLevel READ statusLevel NOTIFY statusLevelChanged)
    // logDirectory: 日志落盘目录（按天分文件），供诊断页展示与打开
    Q_PROPERTY(QString logDirectory READ logDirectory CONSTANT)
    // 告警统计：操作员可在底部状态栏看到错误数量并跳转诊断页
    Q_PROPERTY(int warningCount READ warningCount NOTIFY countersChanged)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY countersChanged)
    Q_PROPERTY(QString lastErrorMessage READ lastErrorMessage NOTIFY countersChanged)
    Q_PROPERTY(QStringList recentAlerts READ recentAlerts NOTIFY countersChanged)
    QML_ELEMENT

public:
    explicit Logger(QObject *parent = nullptr);
    ~Logger() override;
    QML_SINGLETON

public:

    // 返回当前全部日志文本
    QString text() const;
    // 返回当前状态栏文本
    QString statusText() const;
    // 返回当前状态级别
    QString statusLevel() const { return m_statusLevel; }
    int warningCount() const { return m_warningCount; }
    int errorCount() const { return m_errorCount; }
    QString lastErrorMessage() const { return m_lastErrorMessage; }
    QStringList recentAlerts() const { return m_recentAlerts; }
    // 返回日志目录；首次访问时创建
    QString logDirectory() const;

    // 清空所有日志内容
    Q_INVOKABLE void clear();
    // 设置状态栏文本信息
    Q_INVOKABLE void setStatus(const QString &msg);
    // 追加普通信息日志（不改变状态栏级别）
    Q_INVOKABLE void logInfo(const QString &msg);
    // 清空告警计数与最近告警列表（不清空完整日志文本）
    Q_INVOKABLE void clearAlerts();
    // 追加警告日志，记录到界面和 PostgreSQL
    Q_INVOKABLE void logWarning(const QString &msg);
    // 追加错误日志，记录到界面、错误表和 PostgreSQL 日志表
    Q_INVOKABLE void logError(const QString &msg);
    // 追加严重错误日志
    Q_INVOKABLE void logCritical(const QString &msg);

public slots:
    // 向日志末尾追加一条新消息
    void append(const QString &msg);

signals:
    // 当日志文本内容增加（或清空）时发出此信号
    void textChanged();
    // 每当有新的日志消息追加时发出此信号，携带新消息内容
    void newLog(const QString &msg);
    // 结构化日志，供 PostgreSQL 持久化使用
    void entryLogged(const QString &timestamp, const QString &level,
                     const QString &source, const QString &message);
    // 当状态栏文本发生变化时发出此信号
    void statusTextChanged();
    // 当状态栏级别发生变化时发出此信号
    void statusLevelChanged();
    void countersChanged();

private:
    void appendEntry(const QString &level, const QString &source, const QString &msg);
    // 更新状态栏文本与级别（logWarning/logError/logCritical 共用）
    void setStatusLevel(const QString &level, const QString &message);
    // 内存中的日志文本限长，避免长期运行无限增长（磁盘日志不受影响）
    void trimText();
    // 把一条记录追加到当天的日志文件（线程安全）
    void appendToFile(const QString &level, const QString &source, const QString &msg);
    // 日志目录（首次访问时确定并创建）
    QString resolveLogDirectory() const;
    // 按保留天数清理旧日志（MACHINEVISION_LOG_KEEP_DAYS，0 表示不清理）
    void pruneOldLogs();
    // 记录一条告警到最近告警列表（供诊断页显示）
    void appendAlert(const QString &level, const QString &msg);

    mutable QMutex m_fileMutex;
    mutable QString m_logDirectory;
    // 当前打开的日志文件：避免每行日志都 open/close
    mutable QFile m_logFile;
    mutable QString m_logFilePath;
    mutable QDate m_logFileDate;

    QString m_text;
    QString m_statusText;
    int m_warningCount{0};
    int m_errorCount{0};
    QString m_lastErrorMessage;
    QStringList m_recentAlerts;
    QString m_statusLevel{QStringLiteral("info")};
};

#endif // LOGGER_H
