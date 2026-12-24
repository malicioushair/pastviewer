#pragma once

#include <QSettings>

namespace AppSettings {

QString Language(const QSettings & settings);
void SetLanguage(QSettings & settings, const QString & language);
bool ProximityNotificationsEnabled(const QSettings & settings);
void SetProximityNotificationsEnabled(QSettings & settings, bool enabled);

inline constexpr auto CACHE_SIZE_KEY = "cache/sizeMB";
inline constexpr auto DEFAULT_CACHE_MB = 500;
inline constexpr auto MAX_CACHE_MB = 2000;
inline constexpr auto CACHE_STEP_MB = 50;
inline constexpr auto BYTES_PER_MB = 1'000'000LL;

inline bool IsValidCacheSize(int sizeMB)
{
    return sizeMB >= 0 && sizeMB <= MAX_CACHE_MB && sizeMB % CACHE_STEP_MB == 0;
}

inline int CacheSizeMB(const QSettings & settings)
{
    bool ok = false;
    const auto size = settings.value(CACHE_SIZE_KEY, DEFAULT_CACHE_MB).toInt(&ok);
    return ok && IsValidCacheSize(size) ? size : DEFAULT_CACHE_MB;
}
}
