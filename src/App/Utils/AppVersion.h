#pragma once

#include <QString>

namespace PastViewer {

inline QString AppVersion()
{
    return QString("%1.%2.%3").arg(VERSION_MAJOR).arg(VERSION_MINOR).arg(VERSION_PATCH);
}

} // namespace PastViewer
