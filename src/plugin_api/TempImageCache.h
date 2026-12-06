#ifndef TEMPIMAGECACHE_H
#define TEMPIMAGECACHE_H

// 相机插件共用的临时图像缓存：每帧落盘一张 PNG 供界面显示，但必须限制总量，
// 否则连续运行几天后 /tmp 会被几十万个文件塞满。
//
// 用法：
//   TempImageCache cache(QStringLiteral("aravis_camera_acA1300"));
//   const QString path = cache.save(image, &error);
// save() 内部会在超过上限时删除最旧的文件（按文件名中的时间戳排序）。

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QRegularExpression>
#include <QString>
#include <QStringList>

class TempImageCache
{
public:
    // keepCount：保留最近多少张；默认 200 张足够界面回看，也避免占满磁盘
    explicit TempImageCache(QString prefix, int keepCount = 200,
                            const QString &extension = QStringLiteral("png"))
        : m_prefix(sanitize(prefix)), m_keepCount(keepCount > 0 ? keepCount : 200),
          m_extension(extension)
    {
        // 启动时清掉上次运行遗留的旧图；之后按内存队列滚动删除，不再每帧扫描目录
        prune();
    }

    QString prefix() const { return m_prefix; }

    // 保存一张图像；返回路径，失败返回空并写入 error
    QString save(const QImage &image, QString *error)
    {
        const QString path = QDir::tempPath() + QLatin1Char('/') + m_prefix
                + QLatin1Char('_') + QString::number(++m_counter)
                + QLatin1Char('_')
                + QString::number(QDateTime::currentMSecsSinceEpoch())
                + QLatin1Char('.') + m_extension;
        if (!image.save(path, m_extension.toUpper().toUtf8())) {
            if (error)
                *error = QStringLiteral("无法保存临时图像：%1").arg(path);
            return {};
        }
        // 只记录本实例创建的文件，按 FIFO 精确删除最旧的一张：O(1)，无需每个
        // 帧都扫描临时目录（30fps 下扫描目录曾是可观测的开销）
        m_created.append(path);
        while (m_created.size() > m_keepCount)
            QFile::remove(m_created.takeFirst());
        // 本实例的滚动删除是 O(1)；其他实例/上次运行可能留下更多文件，
        // 每 32 张做一次目录级清扫，兼顾上限与开销（不再每帧扫描）
        if (m_counter % 32 == 0)
            prune();
        return path;
    }

    // 清理旧文件：只保留最新的 keepCount 张（启动时也调用一次，清掉上次遗留）
    void prune()
    {
        QDir dir(QDir::tempPath());
        const QStringList names = dir.entryList(
            {m_prefix + QStringLiteral("_*.") + m_extension}, QDir::Files, QDir::NoSort);
        if (names.size() <= m_keepCount)
            return;

        // 文件名形如 prefix_<counter>_<毫秒时间戳>.<ext>，按数值时间戳排序
        // （不要按 QString 排序：那样是字典序，会把 9 排在 10 之后）
        QList<QPair<qint64, QString>> entries;
        entries.reserve(names.size());
        for (const QString &name : names) {
            const QString base = QFileInfo(name).completeBaseName();
            const QStringList parts = base.mid(m_prefix.size() + 1).split(QLatin1Char('_'));
            entries.append({parts.isEmpty() ? 0 : parts.last().toLongLong(), name});
        }
        std::sort(entries.begin(), entries.end(),
                  [](const QPair<qint64, QString> &a, const QPair<qint64, QString> &b) {
                      return a.first < b.first;
                  });

        const int removeCount = entries.size() - m_keepCount;
        for (int i = 0; i < removeCount; ++i)
            QFile::remove(dir.filePath(entries.at(i).second));
    }

private:
    static QString sanitize(const QString &prefix)
    {
        QString value = prefix;
        value.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_-]")),
                      QStringLiteral("_"));
        return value.isEmpty() ? QStringLiteral("camera") : value;
    }

    QString m_prefix;
    QString m_extension;
    int m_keepCount;
    quint64 m_counter{0};
    // 本实例创建、仍保留的临时文件（FIFO，用于精确滚动删除）
    QList<QString> m_created;
};

#endif // TEMPIMAGECACHE_H
