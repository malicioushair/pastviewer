#include "GuiController.h"
#include "App/Controllers/DiagnosticsController/DiagnosticsController.h"

#include <QCameraDevice>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QLocationPermission>
#include <QMediaDevices>
#include <QPermissions>
#include <QPointer>
#include <QQmlContext>
#include <QSettings>
#include <QStandardPaths>
#include <QStringLiteral>
#include <QTimer>
#include <QUrl>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

#include "App/Analytics/Analytics.h"
#include "App/Controllers/GuiController/PhotoNotificationPresenter.h"
#include "App/Controllers/GuiController/TipPromptTracker.h"
#include "App/Controllers/GuiController/platform/Logic.h"
#include "App/Controllers/I18nController/I18nController.h"
#include "App/Controllers/ModelController/PastViewModelController.h"
#include "App/Controllers/ModelController/PositionSourceAdapter.h"
#include "App/Controllers/PurchaseController/PurchaseController.h"
#include "App/Controllers/TourController/TourController.h"
#include "App/Controllers/AutoTourController/AutoTourController.h"
#include "App/Tours/RoutingProvider.h"
#include "App/Tours/DisplayTours.h"
#include "App/Utils/AppSettings.h"
#include "App/Utils/AppVersion.h"
#include "App/Utils/HoleItem.h"
#include "App/Utils/PlatformUtils.h"

#include "glog/logging.h"

using namespace PastViewer;

namespace {

constexpr bool CAMERA_DIAGNOSTICS_ENABLED = ENABLE_CAMERA_DIAGNOSTICS;
constexpr auto MAP_ONBOARDING_KEY = "MapPageIntro";
constexpr auto PHOTO_DETAILS_ONBOARDING_KEY = "PhotoDetailsIntro";
constexpr auto LAST_SHOWN_CHANGELOG_VERSION_KEY = "Changelog/LastShownVersion";


}

struct GuiController::Impl
{
    enum class LocationRequest
    {
        None,
        Foreground,
        Background,
    };

    std::unique_ptr<QQmlApplicationEngine> engine { std::make_unique<QQmlApplicationEngine>() };

    I18nController i18nController { *engine };
    PastVuModelController pastVuModelController;
    QSettings settings {};
    TipPromptTracker purchasePromptTracker {};
    QLocationPermission locationPermission { [] {
        QLocationPermission p;
        p.setAccuracy(QLocationPermission::Precise);
        return p;
    }() };
    QLocationPermission backgroundLocationPermission {};
    QCameraPermission cameraPermission {};
    QString lastSavedImagePath {};
    TourController tourController { *pastVuModelController.GetPositionSource(), nullptr };
    AutoTourGenerator::RoutingProvider routing;
    AutoTourController autoTourController { *pastVuModelController.GetModel(ModelType::Raw), routing };
    Analytics analytics { ANALYTICS_TOKEN, QUrl(ANALYTICS_HOST) };
    PurchaseController purchaseController { analytics };
    DiagnosticsController diagnostics;
    LocationRequest pendingLocationRequest { LocationRequest::None };
    bool isAdmin { false };
    bool locationDisclosureRejected { false };

    Impl()
    {
        if constexpr (Utils::IsAndroid())
            backgroundLocationPermission = [] {
                QLocationPermission p;
                p.setAccuracy(QLocationPermission::Precise);
                p.setAvailability(QLocationPermission::Always);
                return p;
            }();
    }

    void LoadQml()
    {
        engine->
#ifndef NDEBUG
            load(MAIN_QML)
#else
            loadFromModule("PastViewer", "Main")
#endif
            ;
    }
};

GuiController::GuiController(QObject * parent)
    : QObject(parent)
    , m_impl(std::make_unique<Impl>())
{
    qmlRegisterSingletonInstance("I18nController", 1, 0, "I18nController", &m_impl->i18nController);
    qmlRegisterSingletonInstance("PastVuModelController", 1, 0, "PastVuModelController", &m_impl->pastVuModelController);
    qmlRegisterSingletonInstance("DiagnosticsController", 1, 0, "DiagnosticsController", &m_impl->diagnostics);
    qmlRegisterSingletonInstance("GuiController", 1, 0, "GuiController", this);
    qmlRegisterSingletonInstance("AutoTourController", 1, 0, "AutoTourController", &m_impl->autoTourController);
    qmlRegisterSingletonInstance("TourController", 1, 0, "TourController", &m_impl->tourController);
    qmlRegisterSingletonInstance("PurchaseController", 1, 0, "PurchaseController", &m_impl->purchaseController);
    qmlRegisterSingletonInstance("Analytics", 1, 0, "Analytics", &m_impl->analytics);
    qmlRegisterType<HoleItem>("GuiController", 1, 0, "HoleItem");
    qmlRegisterUncreatableType<PositionSourceAdapter>("GuiController", 1, 0, "PositionSourceAdapter", "Cannot create PositionSourceAdapter from QML");
    qmlRegisterUncreatableType<Range>("GuiController", 1, 0, "range", "Range is a value type");
    qmlRegisterUncreatableType<DisplayTourStop>("TourController", 1, 0, "DisplayTourStop", "DisplayTourStop is not meant to be created in qml, it is only passed from C++ as a signal argument");
    qmlRegisterUncreatableMetaObject(ModelType::staticMetaObject, "GuiController", 1, 0, "ModelType", "ModelType is an enum namespace");
    qRegisterMetaType<DisplayTourStop>();
    qRegisterMetaType<QGeoCoordinate>();
    qRegisterMetaType<QGeoPositionInfo>();
    m_impl->engine->addImportPath("qrc:/qt/qml");
    m_impl->LoadQml();

    QJSEngine::setObjectOwnership(&m_impl->diagnostics, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(this, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(&m_impl->i18nController, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(&m_impl->pastVuModelController, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(&m_impl->analytics, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(&m_impl->autoTourController, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(&m_impl->tourController, QJSEngine::CppOwnership);
    QJSEngine::setObjectOwnership(&m_impl->purchaseController, QJSEngine::CppOwnership);

    if (m_impl->engine->rootObjects().isEmpty())
    {
        LOG(ERROR) << "Failed to load QML";
        throw std::runtime_error("Failed to load QML");
    }

    m_impl->analytics.Track("app_opened");

    const auto updateBackgroundLocationTracking = [this] {
        bool enabled = false;
        if constexpr (Utils::IsAndroid())
            enabled = m_impl->pastVuModelController.property("proximityNotificationsEnabled").toBool()
                   && qApp->checkPermission(m_impl->backgroundLocationPermission) == Qt::PermissionStatus::Granted;
        PlatformDependentLogic::SetBackgroundLocationTrackingEnabled(enabled);
    };
    const auto requestBackgroundLocationPermission = [this] {
        if constexpr (Utils::IsAndroid())
        {
            if (!m_impl->pastVuModelController.property("proximityNotificationsEnabled").toBool()
                || qApp->checkPermission(m_impl->locationPermission) != Qt::PermissionStatus::Granted)
                return;

            if (false
                || qApp->checkPermission(m_impl->backgroundLocationPermission) != Qt::PermissionStatus::Undetermined
                || m_impl->locationDisclosureRejected
                || m_impl->pendingLocationRequest != Impl::LocationRequest::None)
                return;
            m_impl->pendingLocationRequest = Impl::LocationRequest::Background;
            emit locationDisclosureRequested();
        }
    };

    connect(&m_impl->pastVuModelController, &PastVuModelController::PositionSourceEmpty, this, [&](const QString & message) { emit showErrorDialog(message); }, Qt::QueuedConnection);
    connect(this, &GuiController::PermissionGranted, &m_impl->pastVuModelController, [this, requestBackgroundLocationPermission, updateBackgroundLocationTracking](const QPermission & permission) {
        if (permission.type() == QLocationPermission::staticMetaObject.metaType())
        {
            m_impl->pastVuModelController.OnPositionPermissionGranted();
            requestBackgroundLocationPermission();
        }

        updateBackgroundLocationTracking();
    });
    connect(&m_impl->pastVuModelController, &PastVuModelController::ProximityNotificationsEnabledChanged, this, [requestBackgroundLocationPermission, updateBackgroundLocationTracking] {
        requestBackgroundLocationPermission();
        updateBackgroundLocationTracking();
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [requestBackgroundLocationPermission, updateBackgroundLocationTracking](Qt::ApplicationState state) {
        if (state != Qt::ApplicationActive)
            return;

        requestBackgroundLocationPermission();
        updateBackgroundLocationTracking();
    });
    connect(&m_impl->pastVuModelController, &PastVuModelController::PhotoAreaApproached, this, [](const QString & photoTitle, int photoId) {
        PhotoNotificationPresenter::PresentPhotoApproach(
            QGuiApplication::applicationState(),
            GuiController::tr("Historical photo nearby"),
            GuiController::tr("You are near \"%1\".").arg(photoTitle),
            photoId,
            [](QString title, QString body, int id) {
                PlatformDependentLogic::ShowPhotoProximityNotification(std::move(title), std::move(body), id);
            });
    });
    connect(&m_impl->tourController, &TourController::ShowErrorMessage, this, &GuiController::showErrorDialog);
    m_impl->purchaseController.SetTipPromptTracker(&m_impl->purchasePromptTracker);
    PlatformDependentLogic::InitializeNotifications([&](int photoId) {
        m_impl->pastVuModelController.SelectPhoto(photoId);
    });
    if constexpr (Utils::IsAndroid())
        if (qApp->checkPermission(m_impl->locationPermission) == Qt::PermissionStatus::Undetermined)
        {
            m_impl->pendingLocationRequest = Impl::LocationRequest::Foreground;
            QTimer::singleShot(0, this, [this] { emit locationDisclosureRequested(); });
        }
        else
            QTimer::singleShot(0, this, requestBackgroundLocationPermission);
    else
        RequestPermission(m_impl->locationPermission);
    updateBackgroundLocationTracking();
    RequestCameraPermission();
}

GuiController::~GuiController() = default;

void GuiController::RespondToLocationDisclosure(bool accepted)
{
    const auto request = m_impl->pendingLocationRequest;
    m_impl->pendingLocationRequest = Impl::LocationRequest::None;
    if (!accepted)
    {
        m_impl->locationDisclosureRejected = true;
        return;
    }
    if (request == Impl::LocationRequest::Foreground)
        RequestPermission(m_impl->locationPermission);
    else if (request == Impl::LocationRequest::Background)
        RequestPermission(m_impl->backgroundLocationPermission);
}

bool GuiController::IsDebug()
{
    return Utils::IsDebug();
}

QString GuiController::GetAppVersion()
{
    return AppVersion();
}

QString GuiController::GetPrivacyPolicy(const QString & languageCode) const
{
    const auto translatedPath = QStringLiteral(":/legal/PrivacyPolicy_%1.txt").arg(languageCode);
    const auto path = QFile::exists(translatedPath)
                        ? translatedPath
                        : ":/legal/PrivacyPolicy.txt";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        LOG(WARNING) << "Failed to load the privacy policy";
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

bool GuiController::CameraDiagnosticsEnabled() const
{
    return CAMERA_DIAGNOSTICS_ENABLED;
}

void GuiController::PlaySelectionHaptic(bool major)
{
    PlatformDependentLogic::PlaySelectionHaptic(major);
}

QString GuiController::GetCameraDiagnostics(const QString & cameraId)
{
    if constexpr (CAMERA_DIAGNOSTICS_ENABLED)
    {
        QString result = QStringLiteral("Qt runtime: %1 | Selected ID: %2\n")
                             .arg(QString::fromLatin1(qVersion()), cameraId);
        result += QStringLiteral("Requested media backend: %1\n")
                      .arg(qEnvironmentVariable("QT_MEDIA_BACKEND", "default"));

#ifdef Q_OS_ANDROID
        const auto context = QNativeInterface::QAndroidApplication::context();
        const auto selectedId = QJniObject::fromString(cameraId);
        const auto report = QJniObject::callStaticObjectMethod(
            "org/qtproject/PastViewer/CameraDiagnostics",
            "describe",
            "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;",
            context.object(),
            selectedId.object());
        result += report.isValid() ? report.toString() : QStringLiteral("Camera2 diagnostics unavailable");
#else
        result += QStringLiteral("Camera2 diagnostics require Android");
#endif

        LOG(INFO) << "PastViewerCameraDiagnostics:\n" << result.toStdString();
        return result;
    }
    else
    {
        return {};
    }
}

bool GuiController::ShouldShowChangelog() const
{
    return m_impl->settings.value(LAST_SHOWN_CHANGELOG_VERSION_KEY).toString() != AppVersion();
}

void GuiController::MarkChangelogShown()
{
    m_impl->settings.setValue(LAST_SHOWN_CHANGELOG_VERSION_KEY, AppVersion());
}

bool GuiController::ShouldShowTipsPrompt()
{
    return true
        && m_impl->purchaseController.HasTipSupport()
        && IsOnboardingStepCompleted(MAP_ONBOARDING_KEY)
        && IsOnboardingStepCompleted(PHOTO_DETAILS_ONBOARDING_KEY)
        && m_impl->purchasePromptTracker.ShouldShowPrompt(QDateTime::currentDateTimeUtc());
}

void GuiController::NotifyCameraModeLeft()
{
    if (ShouldShowTipsPrompt())
        emit tipsPromptRequested();
}

void GuiController::MarkTipsPromptShown()
{
    m_impl->purchasePromptTracker.MarkPromptShown(QDateTime::currentDateTimeUtc());
}

void GuiController::DismissTipsPrompt()
{
    m_impl->purchasePromptTracker.MarkPromptDismissed(QDateTime::currentDateTimeUtc());
}

bool GuiController::IsOnboardingStepCompleted(const QString & key)
{
    m_impl->settings.beginGroup("Onboarding");
    const auto res = m_impl->settings.value(key, false).toBool();
    m_impl->settings.endGroup();
    return res;
}

void GuiController::SetOnboardingStepCompleted(const QString & key)
{
    m_impl->settings.beginGroup("Onboarding");
    m_impl->settings.setValue(key, true);
    m_impl->settings.endGroup();
}

void GuiController::ResetOnboarding()
{
    m_impl->settings.remove("Onboarding");
    emit onboardingReset();
}

void GuiController::RequestCameraPermission()
{
    QMediaDevices devices;
    if (const auto cameras = devices.videoInputs(); cameras.isEmpty())
    {
        LOG(WARNING) << "No cameras available";
        return;
    }

    RequestPermission(m_impl->cameraPermission);
}

bool GuiController::SaveScreenshotToGallery(const QString & filePath)
{
    return PlatformDependentLogic::SaveScreenshotToGallery(filePath);
}

QString GuiController::SaveImage(const QQuickItemGrabResult * grabResult)
{
    if (!grabResult)
    {
        LOG(WARNING) << "SaveImage called with null grabResult";
        return {};
    }

    const auto timestamp = QDateTime::currentDateTime().toString("yyyyMMdd_hhmmss");
    const auto filename = QString("pastviewer_%1.png").arg(timestamp);
    const auto capturesPath = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).absoluteFilePath(qApp->applicationName());
    if (!QDir().mkpath(capturesPath))
    {
        LOG(WARNING) << "Failed to create captures directory: " << capturesPath.toStdString();
        return {};
    }

    const auto filePath = QDir(capturesPath).absoluteFilePath(filename);
    if (!grabResult->saveToFile(filePath))
    {
        LOG(WARNING) << "Failed to save screenshot to:" << filePath.toStdString();
        return {};
    }

    m_impl->lastSavedImagePath = filePath;
    m_impl->purchasePromptTracker.RecordSuccessfulRecreation();
    LOG(INFO) << "Screenshot saved to:" << filePath.toStdString();

    if (Utils::IsMobile() && !SaveScreenshotToGallery(filePath))
        LOG(WARNING) << "Failed to save screenshot to gallery: " << filePath.toStdString();

    return QUrl::fromLocalFile(filePath).toString();
}

bool GuiController::ShareImage()
{
    if (m_impl->lastSavedImagePath.isEmpty())
    {
        LOG(WARNING) << "ShareImage called with no saved image";
        return false;
    }

    return PlatformDependentLogic::ShareFile(m_impl->lastSavedImagePath);
}

void GuiController::RequestPermission(const QPermission & permission)
{
    const auto permissionStatus = qApp->checkPermission(permission);
    const auto permissionName = permission.type().name();
    switch (permissionStatus)
    {
        case Qt::PermissionStatus::Undetermined:
        {
            // permissionName and permission have to be captured by value to make sure they are valid
            qApp->requestPermission(permission, this, [this, permissionName, permission] {
                LOG(INFO) << permissionName << " requested";
                if (qApp->checkPermission(permission) == Qt::PermissionStatus::Granted)
                {
                    emit PermissionGranted(permission);
                    LOG(INFO) << permissionName << " granted";
                }
            });
            break;
        }
        case Qt::PermissionStatus::Denied:
            LOG(WARNING) << permissionName << " denied!";
            break;
        case Qt::PermissionStatus::Granted:
            LOG(INFO) << permissionName << " has already been granted";
            break;
        default:
            assert(false && "We should never get to this branch!");
            throw std::runtime_error("Unknown permission status");
    }
}

void GuiController::ChangeMapMode(MapMode mode)
{
    emit mapModeChanged(mode);
}

int GuiController::GetCacheSizeMB() const
{
    return AppSettings::CacheSizeMB(m_impl->settings);
}

int GuiController::GetMaxCacheSizeMB() const
{
    return AppSettings::MAX_CACHE_MB;
}

int GuiController::GetCacheSizeStepMB() const
{
    return AppSettings::CACHE_STEP_MB;
}

void GuiController::SetCacheSizeMB(int sizeMB)
{
    const auto previous = GetCacheSizeMB();
    if (!AppSettings::IsValidCacheSize(sizeMB) || sizeMB == previous)
        return;
    m_impl->settings.setValue(AppSettings::CACHE_SIZE_KEY, sizeMB);
    if (sizeMB < previous)
        m_impl->routing.TrimCacheAsync();
    emit cacheSizeMBChanged();
}

bool GuiController::GetIsAdmin() const
{
    if constexpr (!Utils::IsMobile())
        return true;
    else
        return m_impl->isAdmin;
}

void GuiController::SetIsAdmin(bool value)
{
    m_impl->isAdmin = value;
    emit isAdminChanged(m_impl->isAdmin);
}
