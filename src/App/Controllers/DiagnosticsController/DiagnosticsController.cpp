#include "DiagnosticsController.h"

#include "App/Analytics/platform/DeviceInfo.h"
#include "App/Controllers/GuiController/platform/Logic.h"
#include "App/Logging/Diagnostics.h"
#include "App/Utils/AppSettings.h"
#include "App/Utils/AppVersion.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFutureWatcher>
#include <QJsonObject>
#include <QLocationPermission>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>
#include <glog/logging.h>

namespace PastViewer {
namespace {

QDir Reports()
{
    const auto cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    return QDir(cache.isEmpty() ? QString() : cache + "/diagnostics");
}

void Cleanup()
{
    if (!FLAGS_log_dir.empty())
        Logging::PruneLogs(QDir(QString::fromStdString(FLAGS_log_dir)));
    const auto reports = Reports();
    if (reports.isAbsolute())
        Logging::PruneReports(reports);
}

} // namespace

struct DiagnosticsController::Impl
{
    QFutureWatcher<QString> report;
    bool busy = false;
};

DiagnosticsController::DiagnosticsController()
    : m_impl(std::make_unique<Impl>())
{
    Cleanup();
    auto * timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &Cleanup);
    timer->start(std::chrono::minutes(5));

    connect(&m_impl->report, &QFutureWatcher<QString>::finished, this, [this] {
        const auto path = m_impl->report.result();
        m_impl->busy = false;
        emit busyChanged();
        if (path.isEmpty() || !PlatformDependentLogic::ShareFile(path))
            emit failed();
    });
}

DiagnosticsController::~DiagnosticsController() = default;

bool DiagnosticsController::GetBusy() const
{
    return m_impl->busy;
}

void DiagnosticsController::ShareLogs()
{
    if (m_impl->busy)
        return;
    const auto reports = Reports();
    if (FLAGS_log_dir.empty() || !reports.isAbsolute())
    {
        emit failed();
        return;
    }
    m_impl->busy = true;
    emit busyChanged();
    const QDir logs(QString::fromStdString(FLAGS_log_dir));
    const QSettings settings;
    QLocationPermission location;
    location.setAccuracy(QLocationPermission::Precise);
    const auto permission = qApp->checkPermission(location);
    QJsonObject device {
        { "version", AppVersion() },
        { "language", AppSettings::Language(settings) },
        { "cacheLimitMB", AppSettings::CacheSizeMB(settings) },
        { "proximityNotifications", AppSettings::ProximityNotificationsEnabled(settings) },
        { "locationPermission", permission == Qt::PermissionStatus::Granted ? "granted"
            : permission == Qt::PermissionStatus::Denied ? "denied" : "undetermined" },
    };
    device.insert("generatedUtc", QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    device.insert("os", QSysInfo::prettyProductName());
    device.insert("model", Platform::DeviceModel());
    device.insert("availableBytes", QStorageInfo(logs).bytesAvailable());
    device.insert("build", BUILD_NUMBER);
    m_impl->report.setFuture(QtConcurrent::run([logs, reports, device] {
        google::FlushLogFiles(google::GLOG_INFO);
        return Logging::CreateReport(logs, reports, device);
    }));
}

} // namespace PastViewer
