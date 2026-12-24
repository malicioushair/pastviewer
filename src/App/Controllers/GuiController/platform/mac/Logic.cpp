#include "App/Controllers/GuiController/platform/Logic.h"

#include <QProcess>

namespace PlatformDependentLogic {

void PlaySelectionHaptic(bool)
{
}

void InitializeNotifications(NotificationTappedHandler)
{
}

void SetBackgroundLocationTrackingEnabled(bool)
{
}

void ShowPhotoProximityNotification(const QString, const QString, int)
{
}

bool SaveScreenshotToGallery(const QString)
{
    return true;
}

bool ShareFile(const QString filePath)
{
    return QProcess::startDetached("/usr/bin/open", {"-R", filePath});
}

} // namespace PlatformDependentLogic
