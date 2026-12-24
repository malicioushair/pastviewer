#pragma once

#include <QSettings>

namespace CacheSettings {
inline constexpr auto KEY = "cache/sizeMB";
inline constexpr auto DEFAULT_MB = 500;
inline constexpr auto MAX_MB = 2000;
inline constexpr auto STEP_MB = 50;
inline constexpr auto BYTES_PER_MB = 1'000'000LL;

inline bool IsValid(int sizeMB)
{
    return sizeMB >= 0 && sizeMB <= MAX_MB && sizeMB % STEP_MB == 0;
}

inline int SizeMB(const QSettings & settings)
{
    bool ok = false;
    const auto size = settings.value(KEY, DEFAULT_MB).toInt(&ok);
    return ok && IsValid(size) ? size : DEFAULT_MB;
}
}
