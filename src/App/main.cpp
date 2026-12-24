#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>

#include <QDir>
#include <QGuiApplication>
#include <QQuickStyle>
#include <QScopeGuard>
#include <QStandardPaths>

#include "Analytics/Analytics.h"
#include "Controllers/GuiController/GuiController.h"
#include "Logging/LogMessageHandler.h"
#include "SentryIntegration/SentryIntegration.h"

#include "glog/logging.h"

#if defined(__ANDROID__)
extern "C" void android_backtrace_log_status();
#endif

using namespace PastViewer;

void InitLogging(const char * execName)
{
    const auto logDir = QDir(QString::fromStdString(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation).toStdString() + "/logs"));
    if (!logDir.exists())
    {
        if (!logDir.mkpath(logDir.absolutePath()))
        {
            LOG(WARNING) << "Failed to create log directory: " << logDir.absolutePath().toStdString();
            return;
        }
    }

    FLAGS_log_dir = logDir.absolutePath().toStdString();
    FLAGS_logtostderr = false;
    FLAGS_max_log_size = 1; // Rotate each severity file at 1 MiB.
    FLAGS_alsologtostderr = true;
    google::InitGoogleLogging(execName);
    google::InstallFailureSignalHandler();
    qInstallMessageHandler(Logging::LogMessageHandler);
}

int RunApplication(int argc, char * argv[])
{
    // Initialize Sentry prior to everything
    const auto success = SentryIntegration::InitSentry(QString("PastViewer@%1.%2.%3")
            .arg(VERSION_MAJOR)
            .arg(VERSION_MINOR)
            .arg(VERSION_PATCH));

    if (!success)
        throw std::runtime_error("Sentry is not initialized!");

    auto sentryShutdown = qScopeGuard([] {
        SentryIntegration::GetPlatform().Shutdown();
    });

    QCoreApplication::setOrganizationName("MyOrg");
    QCoreApplication::setApplicationName("PastViewer");

    InitLogging(argv[0]);

// Log backtrace implementation status (after glog is initialized)
#if defined(__ANDROID__)
    android_backtrace_log_status();
#endif

    QQuickStyle::setStyle("Basic");

    QGuiApplication app(argc, argv);
    GuiController guiController;
    LOG(INFO) << "Starting PastViewer application";
    return QGuiApplication::exec();
}

int main(int argc, char * argv[]) noexcept
{
    try
    {
        return RunApplication(argc, argv);
    }
    catch (const std::exception & error)
    {
        std::cerr << "PastViewer failed to start: " << error.what() << '\n';
        return 1;
    }
    catch (...)
    {
        std::cerr << "PastViewer failed to start with an unknown error\n";
        return 1;
    }
}
