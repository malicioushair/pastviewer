#include <boost/property_tree/ptree.hpp>
#include <cstdint>
#include <glog/logging.h>
#include <valhalla/mjolnir/util.h>

#include "RoutingData.h"
#include "Failure.h"

#include <filesystem>
#include <vector>

#include <QDir>
#include <QDirListing>
#include <QFileInfo>
#include <QStandardPaths>
#include <QTemporaryDir>

namespace RoutingData {
namespace {
constexpr auto REUSE_DISTANCE_METRES = 500.;
constexpr auto BUILD_THREADS = 2;
constexpr auto CACHE_DIRECTORY = "walks-v1";
constexpr auto BUILD_PREFIX = QLatin1StringView("build-");
constexpr auto GRAPH_PREFIX = QLatin1StringView("graph_");
constexpr auto COORDINATE_SEPARATOR = u'_';
constexpr auto COORDINATE_PRECISION = 5;
// Only Valhalla's local road level is published for pedestrian routing.
constexpr auto LOCAL_TILE_DIRECTORY = "2";

QString GraphDirectoryName(const QGeoCoordinate & center)
{
    return GRAPH_PREFIX + QString::number(center.latitude(), 'f', COORDINATE_PRECISION)
         + COORDINATE_SEPARATOR + QString::number(center.longitude(), 'f', COORDINATE_PRECISION);
}

QGeoCoordinate ParseGraphCenter(QStringView name)
{
    if (!name.startsWith(GRAPH_PREFIX))
        return {};
    const auto coordinates = name.sliced(GRAPH_PREFIX.size());
    const auto separator = coordinates.indexOf(COORDINATE_SEPARATOR);
    if (separator < 0)
        return {};
    bool latitudeOk = false;
    bool longitudeOk = false;
    const auto latitude = coordinates.first(separator).toDouble(&latitudeOk);
    const auto longitude = coordinates.sliced(separator + 1).toDouble(&longitudeOk);
    if (!latitudeOk || !longitudeOk)
        return {};
    return QGeoCoordinate(latitude, longitude);
}

QString LocalTilePath(const QString & graph)
{
    return QDir(graph).filePath(LOCAL_TILE_DIRECTORY);
}

Result<QDir> GetCacheDirectory()
{
    const auto root = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
    if (root.isEmpty())
    {
        LOG(WARNING) << "No writable cache";
        return std::unexpected(Error::GraphBuildFailed);
    }
    QDir cache(QDir(root).filePath(CACHE_DIRECTORY));
    if (!cache.mkpath("."))
    {
        LOG(WARNING) << "Cannot create walking map cache";
        return std::unexpected(StorageError(root));
    }
    // A killed process may have left a staging directory behind.
    for (const auto & stale : cache.entryInfoList({ BUILD_PREFIX + "*" }, QDir::Dirs | QDir::NoSymLinks))
        QDir(stale.filePath()).removeRecursively();
    return cache;
}

struct CachedGraph
{
    QFileInfo directory;
    QGeoCoordinate center;
    qint64 bytes {};
};

std::vector<CachedGraph> CachedGraphs(const QDir & cache)
{
    std::vector<CachedGraph> graphs;
    for (const auto & entry : cache.entryInfoList({ GRAPH_PREFIX + "*" }, QDir::Dirs | QDir::NoSymLinks, QDir::Time | QDir::Reversed))
    {
        const auto center = ParseGraphCenter(entry.fileName());
        if (!center.isValid())
            continue;
        if (QFileInfo(LocalTilePath(entry.filePath())).isDir())
            graphs.emplace_back(entry, center);
        else
            QDir(entry.filePath()).removeRecursively();
    }
    return graphs;
}

QString FindReusableGraph(const QDir & cache, const QGeoCoordinate & start)
{
    QFileInfo closest;
    auto bestDistance = REUSE_DISTANCE_METRES;
    for (const auto & graph : CachedGraphs(cache))
    {
        const auto distance = start.distanceTo(graph.center);
        if (distance <= bestDistance)
        {
            closest = graph.directory;
            bestDistance = distance;
        }
    }
    if (closest.filePath().isEmpty())
        return {};

    // Persist recency across launches without relying on filesystem access times.
    std::error_code error;
    std::filesystem::last_write_time(closest.filesystemFilePath(), std::filesystem::file_time_type::clock::now(), error);
    if (error)
        LOG(WARNING) << std::format("Cannot update walking map access time: {}", error.message());
    return closest.filePath();
}

Result<void> BuildRoutingGraph(const QString & pbf, const QString & graph)
{
    boost::property_tree::ptree config;
    config.put("mjolnir.tile_dir", graph.toStdString());
    config.put("mjolnir.concurrency", BUILD_THREADS);
    config.put("mjolnir.hierarchy", false);
    config.put("mjolnir.shortcuts", false);
    config.put("mjolnir.data_processing.use_admin_db", false);
    config.put("mjolnir.data_processing.apply_country_overrides", false);
    if (!valhalla::mjolnir::build_tile_set(config, { pbf.toStdString() }))
    {
        LOG(WARNING) << "Could not build walking graph";
        return std::unexpected(StorageError(QFileInfo(graph).absolutePath()));
    }
    if (!QFileInfo(LocalTilePath(graph)).isDir())
        return std::unexpected(Error::MissingRoutingData);
    return {};
}

Result<QString> PublishRoutingGraph(const QDir & cache, const QGeoCoordinate & start, const QTemporaryDir & staging, const QString & graph)
{
    // Only publish completed tiles. Intermediate OSM files stay in the staging directory.
    const auto destination = cache.filePath(GraphDirectoryName(start));
    const auto ready = staging.filePath("ready");
    if (!QDir().mkdir(ready) || !QDir().rename(LocalTilePath(graph), LocalTilePath(ready)) || !QDir().rename(ready, destination))
    {
        LOG(WARNING) << "Cannot cache walking graph";
        return std::unexpected(StorageError(cache.path()));
    }
    return destination;
}
}

void TrimCache(qint64 limitBytes)
{
    const auto cache = GetCacheDirectory();
    if (!cache)
        return;

    auto graphs = CachedGraphs(*cache);
    using Flag = QDirListing::IteratorFlag;
    auto total = int64_t { 0 };
    for (auto & graph : graphs)
    {
        for (const auto & file : QDirListing(graph.directory.filePath(), Flag::Recursive | Flag::FilesOnly))
            graph.bytes += file.size();
        if (graph.bytes <= limitBytes)
            total += graph.bytes;
    }

    // Oldest first. An oversized graph can serve one walk without displacing the cache.
    for (const auto & graph : graphs)
    {
        const auto oversized = graph.bytes > limitBytes;
        if (limitBytes > 0 && !oversized && total <= limitBytes)
            continue;
        if (!QDir(graph.directory.filePath()).removeRecursively())
            LOG(WARNING) << "Cannot remove cached walking map";
        else if (!oversized)
            total -= graph.bytes;
    }
}

Result<QString> PrepareRoutingGraph(const QGeoCoordinate & start, const QFuture<void> & future)
try
{
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    const auto cache = GetCacheDirectory();
    if (!cache)
        return std::unexpected(cache.error());
    const auto cachedGraph = FindReusableGraph(*cache, start);
    if (!cachedGraph.isEmpty())
        return cachedGraph;

    QTemporaryDir staging(cache->filePath(BUILD_PREFIX + "XXXXXX"));
    if (!staging.isValid())
    {
        LOG(WARNING) << "Cannot create temporary walking map: " << staging.errorString().toStdString();
        return std::unexpected(StorageError(cache->path()));
    }
    const auto pbf = staging.filePath("area.osm.pbf");
    if (const auto result = Download(pbf, start, future); !result)
        return std::unexpected(result.error());
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    const auto graph = staging.filePath("graph");
    if (const auto result = BuildRoutingGraph(pbf, graph); !result)
        return std::unexpected(result.error());
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    return PublishRoutingGraph(*cache, start, staging, graph);
}
catch (const std::exception & e)
{
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    LOG(WARNING) << "Walking graph preparation failed: " << e.what();
    return std::unexpected(ProcessingError(e, Error::GraphBuildFailed));
}
}
