// SystemMonitor.cpp —— 按平台读取内存占用百分比，每秒刷新一次。

#include "SystemMonitor.h"

#include <QDebug>
#include <QFile>
#include <QStorageInfo>
#include <algorithm>

#if defined(Q_OS_MACOS)
#include <mach/mach.h>
#include <mach/mach_host.h>
#elif defined(Q_OS_LINUX)
#include <QRegularExpression>
#endif

SystemMonitor::SystemMonitor(QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    connect(m_timer, &QTimer::timeout, this, &SystemMonitor::updateMetrics);
    m_timer->start(1000);
    updateMetrics();
}

int SystemMonitor::readDiskUsagePercent()
{
    const QStorageInfo storage = QStorageInfo::root();
    if (!storage.isValid() || storage.bytesTotal() <= 0)
        return -1;
    const qint64 used = storage.bytesTotal() - storage.bytesAvailable();
    return std::clamp(int((used * 100) / storage.bytesTotal()), 0, 100);
}

int SystemMonitor::readCpuUsagePercent()
{
    quint64 total = 0;
    quint64 idle = 0;
#if defined(Q_OS_MACOS)
    host_cpu_load_info_data_t cpuLoad{};
    mach_msg_type_number_t count = HOST_CPU_LOAD_INFO_COUNT;
    const mach_port_t hostPort = mach_host_self();
    if (host_statistics(hostPort, HOST_CPU_LOAD_INFO,
                        reinterpret_cast<host_info_t>(&cpuLoad), &count) != KERN_SUCCESS)
        return -1;
    for (int i = 0; i < CPU_STATE_MAX; ++i)
        total += cpuLoad.cpu_ticks[i];
    idle = cpuLoad.cpu_ticks[CPU_STATE_IDLE];
#elif defined(Q_OS_LINUX)
    QFile stat(QStringLiteral("/proc/stat"));
    if (!stat.open(QIODevice::ReadOnly | QIODevice::Text))
        return -1;
    const QByteArray line = stat.readLine();
    const QList<QByteArray> parts = line.simplified().split(' ');
    if (parts.size() < 5 || parts.first() != "cpu")
        return -1;
    for (int i = 1; i < parts.size(); ++i)
        total += parts.at(i).toULongLong();
    idle = parts.value(4).toULongLong();
#else
    return -1;
#endif
    if (total == 0)
        return -1;
    const quint64 totalDelta = total - m_prevCpuTotal;
    const quint64 idleDelta = idle - m_prevCpuIdle;
    m_prevCpuTotal = total;
    m_prevCpuIdle = idle;
    if (totalDelta == 0)
        return -1;
    return std::clamp(int(((totalDelta - idleDelta) * 100) / totalDelta), 0, 100);
}

int SystemMonitor::readMemoryUsagePercent()
{
#if defined(Q_OS_MACOS)
    mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
    vm_statistics64_data_t vmStats{};
    const mach_port_t hostPort = mach_host_self();
    if (host_statistics64(hostPort, HOST_VM_INFO64,
                          reinterpret_cast<host_info64_t>(&vmStats), &count) != KERN_SUCCESS) {
        qWarning() << "SystemMonitor: host_statistics64 failed";
        return -1;
    }
    const int64_t usedPages = vmStats.active_count + vmStats.wire_count
            + vmStats.speculative_count;
    const int64_t totalPages = usedPages + vmStats.free_count + vmStats.inactive_count;
    if (totalPages <= 0)
        return -1;
    return std::clamp(int((usedPages * 100) / totalPages), 0, 100);
#elif defined(Q_OS_LINUX)
    QFile meminfo(QStringLiteral("/proc/meminfo"));
    if (!meminfo.open(QIODevice::ReadOnly | QIODevice::Text))
        return -1;
    const QString text = QString::fromLatin1(meminfo.readAll());
    const QRegularExpression totalRe(QStringLiteral("MemTotal:\\s*(\\d+)"));
    const QRegularExpression availableRe(QStringLiteral("MemAvailable:\\s*(\\d+)"));
    const auto totalMatch = totalRe.match(text);
    const auto availableMatch = availableRe.match(text);
    if (!totalMatch.hasMatch() || !availableMatch.hasMatch())
        return -1;
    const qint64 total = totalMatch.captured(1).toLongLong();
    const qint64 available = availableMatch.captured(1).toLongLong();
    if (total <= 0)
        return -1;
    return std::clamp(int(((total - available) * 100) / total), 0, 100);
#else
    return -1;
#endif
}

void SystemMonitor::updateMetrics()
{
    const int cpu = readCpuUsagePercent();
    if (cpu >= 0 && cpu != m_cpuUsagePercent) {
        m_cpuUsagePercent = cpu;
        emit cpuUsageChanged();
    }

    const int memory = readMemoryUsagePercent();
    if (memory >= 0 && memory != m_memoryUsagePercent) {
        m_memoryUsagePercent = memory;
        emit memoryUsageChanged();
    }

    const int disk = readDiskUsagePercent();
    if (disk >= 0 && disk != m_diskUsagePercent) {
        m_diskUsagePercent = disk;
        emit diskUsageChanged();
    }
}
