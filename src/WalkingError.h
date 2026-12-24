#pragma once

#include <expected>

namespace Walking {
enum class Error
{
    Cancelled,
    DownloadFailed,
    GraphBuildFailed,
    InvalidOptions,
    InvalidResponse,
    InvalidGeometry,
    InvalidRoutingData,
    InsufficientStorage,
    InsufficientPhotos,
    MissingRoutingData,
    NetworkUnavailable,
    NoFeasibleRoute,
    OverBudget,
    Timeout,
};

template <typename T>
using Result = std::expected<T, Error>;
}
