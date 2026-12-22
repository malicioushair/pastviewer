#include <boost/property_tree/ptree.hpp>
#include <valhalla/mjolnir/util.h>

#include "RoutingData.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace RoutingData {
namespace {
constexpr auto CACHE_LIFETIME = std::chrono::hours(2);
constexpr auto REUSE_DISTANCE_METRES = 500.;
constexpr auto BUILD_THREADS = 2;

QDir GetCacheDirectory()
{
    const auto root = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (root.isEmpty())
        throw std::runtime_error("No writable cache");
    QDir cache(root + "/walks-v1");
    if (!cache.mkpath("."))
        throw std::runtime_error("Cannot create walking map cache");
    // A killed process may have left a staging directory behind.
    for (const auto & stale : cache.entryInfoList({ "build-*" }, QDir::Dirs | QDir::NoSymLinks))
        QDir(stale.filePath()).removeRecursively();
    return cache;
}

QString FindReusableGraph(const QDir & cache, const QGeoCoordinate & start)
{
    const auto cutoff = QDateTime::currentDateTimeUtc().addDuration(-CACHE_LIFETIME);
    for (const auto & entry : cache.entryInfoList({ "graph_*" }, QDir::Dirs | QDir::NoSymLinks))
    {
        const auto parts = entry.fileName().split('_');
        if (parts.size() != 3)
            continue;
        const QGeoCoordinate center(parts.at(1).toDouble(), parts.at(2).toDouble());
        if (true
            && entry.lastModified() >= cutoff
            && start.distanceTo(center) <= REUSE_DISTANCE_METRES
            && QDir(entry.filePath()).exists("2"))
            return entry.filePath();
        QDir(entry.filePath()).removeRecursively();
    }
    return {};
}

void BuildRoutingGraph(const QString & pbf, const QString & graph)
{
    boost::property_tree::ptree config;
    config.put("mjolnir.tile_dir", graph.toStdString());
    config.put("mjolnir.concurrency", BUILD_THREADS);
    config.put("mjolnir.hierarchy", false);
    config.put("mjolnir.shortcuts", false);
    config.put("mjolnir.data_processing.use_admin_db", false);
    config.put("mjolnir.data_processing.apply_country_overrides", false);
    if (!valhalla::mjolnir::build_tile_set(config, { pbf.toStdString() }) || !QDir(graph).exists("2"))
        throw std::runtime_error("Could not build walking graph");
}

QString PublishRoutingGraph(const QDir & cache, const QGeoCoordinate & start, const QTemporaryDir & staging, const QString & graph)
{
    // Only publish completed tiles. Intermediate OSM files stay in the staging directory.
    const auto destination = cache.filePath(QString("graph_%1_%2").arg(start.latitude(), 0, 'f', 5).arg(start.longitude(), 0, 'f', 5));
    const auto ready = staging.filePath("ready");
    if (!QDir().mkdir(ready) || !QDir().rename(graph + "/2", ready + "/2") || !QDir().rename(ready, destination))
        throw std::runtime_error("Cannot cache walking graph");
    return destination;
}
}

CancellableResult<QString> PrepareRoutingGraph(const QGeoCoordinate & start, const QFuture<void> & future)
{
    if (future.isCanceled())
        return std::unexpected(Cancelled{});
    const auto cache = GetCacheDirectory();
    const auto cachedGraph = FindReusableGraph(cache, start);
    if (!cachedGraph.isEmpty())
        return cachedGraph;

    QTemporaryDir staging(cache.filePath("build-XXXXXX"));
    if (!staging.isValid())
        throw std::runtime_error("Cannot create temporary walking map");
    const auto pbf = staging.filePath("area.osm.pbf");
    if (!Download(pbf, start, future) || future.isCanceled())
        return std::unexpected(Cancelled{});
    const auto graph = staging.filePath("graph");
    BuildRoutingGraph(pbf, graph);
    if (future.isCanceled())
        return std::unexpected(Cancelled{});
    return PublishRoutingGraph(cache, start, staging, graph);
}
}
