#pragma once

#include <QGeoCoordinate>
#include <QFuture>

#include <expected>

namespace RoutingData {
struct Cancelled {};

template <typename T>
using CancellableResult = std::expected<T, Cancelled>;

CancellableResult<QString> PrepareRoutingGraph(const QGeoCoordinate & start, const QFuture<void> & future);
CancellableResult<void> Download(const QString & output, const QGeoCoordinate & start, const QFuture<void> & future);
}
