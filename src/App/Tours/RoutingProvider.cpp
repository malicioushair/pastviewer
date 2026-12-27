#include <chrono>
#include <exception>
#include <functional>
#include <mutex>
#include <sstream>
#include <utility>

#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QThreadPool>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <boost/property_tree/json_parser.hpp>
#include <valhalla/exceptions.h>
#include <valhalla/tyr/actor.h>

#include "App/Utils/AppSettings.h"
#include "RoutingData/RoutingData.h"
#include "Polyline6.h"
#include "RoutingProvider.h"

namespace AutoTourGenerator {
namespace {

constexpr auto REQUEST_TIMEOUT = std::chrono::minutes { 3 };
constexpr auto LOCK_POLL = std::chrono::milliseconds { 100 };
std::timed_mutex graphMutex;

void TrimCache()
{
    RoutingData::TrimCache(AppSettings::CacheSizeMB(QSettings {}) * AppSettings::BYTES_PER_MB);
}

QJsonArray Locations(const std::vector<QGeoCoordinate> & points)
{
    QJsonArray locations;
    for (const auto & point : points)
        locations.append(QJsonObject {
            { "lat", point.latitude()  },
            { "lon", point.longitude() }
        });
    return locations;
}

Result<Matrix> ParseMatrix(const QJsonObject & response, int count)
{
    const auto rows = response.value("sources_to_targets").toArray();
    if (rows.size() != count)
        return std::unexpected(Error::InvalidResponse);

    Matrix matrix(count, std::vector<std::optional<Travel>>(count));
    for (int i = 0; i < count; ++i)
    {
        const auto row = rows.at(i).toArray();
        if (row.size() != count)
            return std::unexpected(Error::InvalidResponse);
        for (int j = 0; j < count; ++j)
        {
            const auto cell = row.at(j).toObject();
            const auto time = cell.value("time");
            const auto distance = cell.value("distance");
            if (row.at(j).isNull() || (time.isNull() && distance.isNull()))
                continue;
            if (time.toDouble(-1) < 0 || distance.toDouble(-1) < 0)
                return std::unexpected(Error::InvalidResponse);
            matrix[i][j] = Travel { time.toDouble(), distance.toDouble() * METRES_PER_KILOMETRE };
        }
    }
    return matrix;
}

using Walk = Result<DisplayTour>;

std::string Request(QJsonObject body, double speed)
{
    body.insert("costing", "pedestrian");
    body.insert("units", "kilometers");
    QJsonObject pedestrian;
    pedestrian.insert("walking_speed", speed);
    QJsonObject costingOptions;
    costingOptions.insert("pedestrian", pedestrian);
    body.insert("costing_options", costingOptions);
    return QJsonDocument(body).toJson(QJsonDocument::Compact).toStdString();
}

QJsonObject Response(const std::string & json)
{
    return QJsonDocument::fromJson(QByteArray::fromStdString(json)).object();
}

Result<std::vector<Leg>> ParseLegs(const QJsonObject & response)
{
    const auto trip = response.value("trip").toObject();
    if (trip.value("units").toString() != "kilometers" || !trip.value("legs").isArray())
        return std::unexpected(Error::InvalidResponse);
    std::vector<Leg> legs;
    for (const auto & value : trip.value("legs").toArray())
    {
        const auto leg = value.toObject();
        const auto summary = leg.value("summary").toObject();
        legs.push_back(Leg {
            { summary.value("time").toDouble(-1), summary.value("length").toDouble(-1) * METRES_PER_KILOMETRE },
            DecodeShape(leg.value("shape").toString().toLatin1())
        });
    }
    return legs;
}

struct CancellationException : std::exception {};

Walk Calculate(const QString & tileExtract, const AutoTourOptions & options, std::vector<Candidate> & candidates, const QFuture<void> & future)
{
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    // Serialize Mjolnir builds and keep the cache stable while the reader uses it.
    while (!graphMutex.try_lock_for(LOCK_POLL))
    {
        if (future.isCanceled())
            return std::unexpected(Error::Cancelled);
    }
    std::lock_guard lock(graphMutex, std::adopt_lock);
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    if (!tileExtract.isEmpty() && !QFileInfo(tileExtract).isFile())
        return std::unexpected(Error::MissingRoutingData);
    QFile file(":/routing/Valhalla.json");
    if (!file.open(QIODevice::ReadOnly))
        return std::unexpected(Error::InvalidResponse);
    std::istringstream json(file.readAll().toStdString());
    boost::property_tree::ptree config;
    boost::property_tree::read_json(json, config);
    // Destroy Valhalla readers before evicting tiles, including when retention is disabled.
    const auto cleanup = qScopeGuard([&tileExtract] {
        if (tileExtract.isEmpty())
            TrimCache();
    });
    if (tileExtract.isEmpty())
    {
        const auto graph = RoutingData::PrepareRoutingGraph(options.start, future);
        if (!graph)
            return std::unexpected(graph.error());
        config.put("mjolnir.tile_dir", graph->toStdString());
    }
    else
        config.put("mjolnir.tile_extract", tileExtract.toStdString());
    valhalla::baldr::GraphReader reader(config.get_child("mjolnir"));
    if (reader.GetTileSet().empty())
        return std::unexpected(Error::MissingRoutingData);
    // Valhalla polls a void callback, so cancellation must unwind its search.
    const std::function<void()> interrupt = [&future] {
        if (future.isCanceled())
            throw CancellationException{};
    };
    valhalla::tyr::actor_t actor(config, reader, true);

    const auto locations = Locations(MatrixLocations(options.start, candidates));
    const QJsonObject matrixBody {
        { "sources", locations },
        { "targets", locations },
        { "verbose", true      }
    };
    const auto matrixRequest = Request(matrixBody, options.walkingSpeedKmh);
    const auto matrix = ParseMatrix(Response(actor.matrix(matrixRequest, &interrupt)), static_cast<int>(locations.size()));
    if (!matrix)
        return std::unexpected(matrix.error());
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    const auto order = Optimize(options, candidates, *matrix);
    if (!order)
        return std::unexpected(order.error());

    std::vector<Candidate> stops;
    stops.reserve(order->size());
    for (int index : *order)
        stops.push_back(std::move(candidates[index - 1]));

    while (true)
    {
        if (future.isCanceled())
            return std::unexpected(Error::Cancelled);
        const auto points = Waypoints(options, stops);
        const QJsonObject routeBody {
            { "locations", Locations(points) },
            { "shape_format", "polyline6" }
        };
        const auto request = Request(routeBody, options.walkingSpeedKmh);
        const auto legs = ParseLegs(Response(actor.route(request, &interrupt)));
        if (!legs)
            return std::unexpected(legs.error());
        const auto route = Validate(options, stops, points, *legs);
        if (route)
            return ToDisplayTour(*route);
        if (route.error() != Error::OverBudget || stops.size() <= MINIMUM_STOPS)
            return std::unexpected(route.error());
        stops.pop_back();
    }
}

void GenerateWalk(QPromise<Walk> & promise, QString tileExtract, AutoTourOptions options, std::vector<Candidate> candidates)
{
    try
    {
        const QFuture<void> future = promise.future();
        auto result = Calculate(tileExtract, options, candidates, future);
        if (!future.isCanceled())
            promise.addResult(std::move(result));
    }
    catch (const CancellationException &)
    {
        return;
    }
    catch (const valhalla::valhalla_exception_t & e)
    {
        static constexpr auto UNCONNECTED_REGIONS = 170;
        static constexpr auto NO_NEARBY_EDGES = 171;
        static constexpr auto NO_PATH = 442;
        const auto error = e.code == UNCONNECTED_REGIONS || e.code == NO_NEARBY_EDGES || e.code == NO_PATH
                             ? Error::NoFeasibleRoute
                             : Error::InvalidResponse;
        if (!promise.isCanceled())
            promise.addResult(Walk(std::unexpected(error)));
    }
    catch (const std::exception &)
    {
        if (!promise.isCanceled())
            promise.addResult(Walk(std::unexpected(Error::InvalidResponse)));
    }
}
}

struct RoutingProvider::Impl
{
    QString tileExtract {};
    QFutureWatcher<Walk> * pending {};
};

RoutingProvider::RoutingProvider(QString tileExtract, QObject * parent)
    : QObject(parent)
    , m_impl(std::make_unique<Impl>(std::move(tileExtract)))
{
}

RoutingProvider::~RoutingProvider()
{
    Cancel();
}

void RoutingProvider::TrimCacheAsync()
{
    QThreadPool::globalInstance()->start([] {
        std::lock_guard lock(graphMutex);
        TrimCache();
    });
}

void RoutingProvider::Cancel()
{
    if (auto * pending = std::exchange(m_impl->pending, nullptr))
        pending->cancel();
}

void RoutingProvider::Generate(const AutoTourOptions & options, const QAbstractItemModel & rawModel, Callback callback)
{
    Cancel();
    auto candidates = Select(options, Snapshot(rawModel));
    if (!candidates)
        return callback(std::unexpected(candidates.error()));

    auto * watcher = new QFutureWatcher<Walk>(this);
    m_impl->pending = watcher;
    connect(watcher, &QFutureWatcher<Walk>::finished, this, [this, watcher, callback = std::move(callback)] {
        watcher->deleteLater();
        if (watcher != m_impl->pending)
            return;
        m_impl->pending = nullptr;
        if (watcher->isCanceled())
            return callback(std::unexpected(Error::Timeout));
        callback(watcher->future().takeResult());
    });
    QTimer::singleShot(REQUEST_TIMEOUT, watcher, [watcher] {
        if (!watcher->isFinished())
            watcher->cancel();
    });
    watcher->setFuture(QtConcurrent::run(GenerateWalk, m_impl->tileExtract, options, std::move(*candidates)));
}
}
