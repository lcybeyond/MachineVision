// Logger.cpp - 日志记录器实现
// 提供带时间戳的日志追加功能，支持状态消息管理和日志清空操作。
// 用于在界面中实时显示运行日志和状态信息。

#include "Logger.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QMutexLocker>

namespace {
// 内存中保留的最大日志字符数；磁盘日志不截断
constexpr int kMaxTextCharacters = 256 * 1024;
}

Logger::~Logger()
{
    QMutexLocker locker(&m_fileMutex);
    if (m_logFile.isOpen())
        m_logFile.close();
}

Logger::Logger(QObject *parent)
    : QObject(parent)
{
    // 启动时清理过期日志，再写入本次启动记录，保证每次运行都有当天文件
    pruneOldLogs();
    appendEntry(QStringLiteral("info"), QStringLiteral("app"),
                QStringLiteral("日志系统启动"));
}

// 获取当前完整的日志文本
QString Logger::text() const
{
    return m_text;
}

// 清空所有日志内容
// 清空日志文本并发射变更信号，通知 UI 刷新
void Logger::clear()
{
    m_text.clear();
    m_warningCount = 0;
    m_errorCount = 0;
    m_lastErrorMessage.clear();
    m_recentAlerts.clear();
    emit countersChanged();
    emit textChanged();
}

QString Logger::logDirectory() const
{
    return resolveLogDirectory();
}

// 日志目录：优先环境变量，其次与应用配置一致的数据根，最后是应用目录
QString Logger::resolveLogDirectory() const
{
    QMutexLocker locker(&m_fileMutex);
    if (!m_logDirectory.isEmpty())
        return m_logDirectory;

    QString base = qEnvironmentVariable("MACHINEVISION_LOG_DIR");
    if (base.trimmed().isEmpty()) {
        const QString overrideBase = qEnvironmentVariable("MACHINEVISION_BASE_DIR");
        base = overrideBase.trimmed().isEmpty()
                ? QDir::cleanPath(QCoreApplication::applicationDirPath() + "/../../..")
                : QDir::cleanPath(overrideBase);
        base += QStringLiteral("/Logs");
    }
    QDir().mkpath(base);
    m_logDirectory = QDir(base).absolutePath();
    return m_logDirectory;
}

void Logger::pruneOldLogs()
{
    const QString directory = resolveLogDirectory();
    if (directory.isEmpty())
        return;

    bool ok = false;
    int keepDays = qEnvironmentVariableIntValue("MACHINEVISION_LOG_KEEP_DAYS", &ok);
    if (!ok)
        keepDays = 30;
    if (keepDays <= 0)
        return;

    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-keepDays);
    const QFileInfoList files = QDir(directory)
                                    .entryInfoList({QStringLiteral("machinevision-*.log")},
                                                   QDir::Files);
    for (const QFileInfo &info : files) {
        if (info.lastModified() < cutoff)
            QFile::remove(info.absoluteFilePath());
    }
}

// 超长时按行裁剪最旧的内容，保持行边界完整
void Logger::trimText()
{
    if (m_text.size() <= kMaxTextCharacters)
        return;
    const int cut = m_text.size() - kMaxTextCharacters;
    const int lineBreak = m_text.indexOf(QLatin1Char('\n'), cut);
    m_text = lineBreak < 0 ? m_text.right(kMaxTextCharacters)
                           : m_text.mid(lineBreak + 1);
}

void Logger::appendToFile(const QString &level, const QString &source,
                          const QString &msg)
{
    const QString directory = resolveLogDirectory();
    if (directory.isEmpty())
        return;

    const QDateTime now = QDateTime::currentDateTime();
    const QString path = directory + QLatin1Char('/')
            + QStringLiteral("machinevision-") + now.toString(QStringLiteral("yyyy-MM-dd"))
            + QStringLiteral(".log");

    QMutexLocker locker(&m_fileMutex);
    const QDate today = now.date();
    if (!m_logFile.isOpen() || m_logFileDate != today) {
        if (m_logFile.isOpen())
            m_logFile.close();
        m_logFile.setFileName(path);
        if (!m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
            return;
        m_logFileDate = today;
    }
    const QByteArray line = (now.toString(Qt::ISODate) + QLatin1Char(' ')
                             + level + QLatin1Char(' ') + source + QLatin1Char(' ')
                             + msg + QLatin1Char('\n')).toUtf8();
    m_logFile.write(line);
    // 立即刷新：现场 tail -f 与诊断页需要马上看到日志；仍然避免了每行 open/close
    m_logFile.flush();
}

// 获取当前状态文本
QString Logger::statusText() const
{
    return m_statusText;
}

// 设置状态栏消息
// 仅在消息变化时更新并发射信号，避免不必要的 UI 刷新
void Logger::setStatus(const QString &msg)
{
    bool changed = false;
    if (m_statusText != msg) {
        m_statusText = msg;
        emit statusTextChanged();
        changed = true;
    }
    if (m_statusLevel != QLatin1String("info")) {
        m_statusLevel = QStringLiteral("info");
        emit statusLevelChanged();
        changed = true;
    }
    Q_UNUSED(changed)
}

// 追加一条带时间戳的日志记录
// 自动添加 HH:mm:ss 格式的时间前缀，每条日志独占一行
void Logger::append(const QString &msg)
{
    appendEntry(QStringLiteral("info"), QStringLiteral("app"), msg);
}

void Logger::logInfo(const QString &msg)
{
    append(msg);
}

void Logger::appendAlert(const QString &level, const QString &msg)
{
    m_recentAlerts.append(QDateTime::currentDateTime().toString("HH:mm:ss")
                          + " [" + level + "] " + msg);
    while (m_recentAlerts.size() > 20)
        m_recentAlerts.removeFirst();
}

void Logger::clearAlerts()
{
    m_warningCount = 0;
    m_errorCount = 0;
    m_lastErrorMessage.clear();
    m_recentAlerts.clear();
    emit countersChanged();
}

void Logger::logWarning(const QString &msg)
{
    ++m_warningCount;
    appendAlert(QStringLiteral("warning"), msg);
    emit countersChanged();
    setStatusLevel(QStringLiteral("warning"), msg);
    appendEntry(QStringLiteral("warning"), QStringLiteral("app"), msg);
}

void Logger::logError(const QString &msg)
{
    ++m_errorCount;
    m_lastErrorMessage = msg;
    appendAlert(QStringLiteral("error"), msg);
    emit countersChanged();
    appendEntry(QStringLiteral("error"), QStringLiteral("app"), msg);
    setStatusLevel(QStringLiteral("error"), msg);
}

void Logger::logCritical(const QString &msg)
{
    ++m_errorCount;
    m_lastErrorMessage = msg;
    appendAlert(QStringLiteral("critical"), msg);
    emit countersChanged();
    appendEntry(QStringLiteral("critical"), QStringLiteral("app"), msg);
    setStatusLevel(QStringLiteral("critical"), msg);
}

void Logger::setStatusLevel(const QString &level, const QString &message)
{
    if (m_statusText != message) {
        m_statusText = message;
        emit statusTextChanged();
    }
    if (m_statusLevel != level) {
        m_statusLevel = level;
        emit statusLevelChanged();
    }
}

void Logger::appendEntry(const QString &level, const QString &source, const QString &msg)
{
    QString ts = QDateTime::currentDateTime().toString("HH:mm:ss");
    QString line = QString("[%1] %2").arg(ts, msg);
    m_text += line + "\n";
    trimText();
    appendToFile(level, source, msg);
    emit newLog(line);
    emit textChanged();
    emit entryLogged(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),
                     level, source, msg);
}
