#include "App/Controllers/GuiController/platform/Logic.h"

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

bool ShareImage(const QString)
{
    return true;
}

} // namespace PlatformDependentLogic
