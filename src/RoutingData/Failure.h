#pragma once

#include "RoutingData.h"

#include <QNetworkReply>
#include <QStorageInfo>

#include <system_error>

namespace RoutingData {

inline Error DownloadError(QNetworkReply::NetworkError error)
{
    switch (error)
    {
        case QNetworkReply::HostNotFoundError:
        case QNetworkReply::TemporaryNetworkFailureError:
        case QNetworkReply::NetworkSessionFailedError:
            return Error::NetworkUnavailable;
        default:
            return Error::DownloadFailed;
    }
}

inline Error StorageError(const QString & path)
{
    const QStorageInfo storage(path);
    if (storage.isValid() && storage.isReady() && storage.bytesAvailable() == 0)
        return Error::InsufficientStorage;
    return Error::GraphBuildFailed;
}

inline Error ProcessingError(const std::exception & exception, Error fallback)
{
    const auto * error = dynamic_cast<const std::system_error *>(&exception);
    if (error && error->code() == std::errc::no_space_on_device)
        return Error::InsufficientStorage;
    return fallback;
}
}
