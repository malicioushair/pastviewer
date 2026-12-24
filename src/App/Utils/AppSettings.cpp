#include "AppSettings.h"

#include "App/Models/I18nModel.h"

#include <QLocale>

#include <algorithm>

namespace AppSettings {
namespace {
constexpr auto LANGUAGE = "language";
constexpr auto PROXIMITY_NOTIFICATIONS_ENABLED = "ProximityNotificationsEnabled";
} // namespace

QString Language(const QSettings & settings)
{
    const auto language = settings.value(LANGUAGE).toString();
    if (!language.isEmpty())
        return language;

    const auto & languages = I18nModel::GetAllLanguages();
    for (const auto & locale : QLocale::system().uiLanguages())
    {
        if (std::ranges::find(languages, locale, &I18nModel::LanguageItem::code) != languages.end())
            return locale;
    }
    return {};
}

void SetLanguage(QSettings & settings, const QString & language)
{
    settings.setValue(LANGUAGE, language);
}

bool ProximityNotificationsEnabled(const QSettings & settings)
{
    return settings.value(PROXIMITY_NOTIFICATIONS_ENABLED, true).toBool();
}

void SetProximityNotificationsEnabled(QSettings & settings, bool enabled)
{
    settings.setValue(PROXIMITY_NOTIFICATIONS_ENABLED, enabled);
}

} // namespace AppSettings
