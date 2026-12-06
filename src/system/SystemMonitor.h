// SystemMonitor.h
// 系统资源监控：定时采集 CPU、内存、磁盘占用百分比，通知 QML 界面。

#ifndef SYSTEMMONITOR_H
#define SYSTEMMONITOR_H

#include <QObject>
#include <QTimer>
#include <QtQml/qqmlregistration.h>

class SystemMonitor : public QObject
{
    Q_OBJECT
    // 当前资源占用百分比（0-100），每秒刷新
    Q_PROPERTY(int cpuUsagePercent READ cpuUsagePercent NOTIFY cpuUsageChanged)
    Q_PROPERTY(int memoryUsagePercent READ memoryUsagePercent NOTIFY memoryUsageChanged)
    Q_PROPERTY(int diskUsagePercent READ diskUsagePercent NOTIFY diskUsageChanged)
    QML_ELEMENT

public:
    explicit SystemMonitor(QObject *parent = nullptr);
    ~SystemMonitor() override = default;

    int cpuUsagePercent() const { return m_cpuUsagePercent; }
    int memoryUsagePercent() const { return m_memoryUsagePercent; }
    int diskUsagePercent() const { return m_diskUsagePercent; }

signals:
    void cpuUsageChanged();
    void memoryUsageChanged();
    void diskUsageChanged();

private slots:
    void updateMetrics();

private:
    // 读取资源占用百分比；不支持的平台返回 -1
    static int readMemoryUsagePercent();
    static int readDiskUsagePercent();
    int readCpuUsagePercent();

    int m_cpuUsagePercent{0};
    int m_memoryUsagePercent{0};
    int m_diskUsagePercent{0};
    quint64 m_prevCpuTotal{0};
    quint64 m_prevCpuIdle{0};
    QTimer *m_timer{nullptr};
};

#endif // SYSTEMMONITOR_H
