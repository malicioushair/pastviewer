#include <chrono>
#include <cstdint>
#include <functional>
#include <limits>
#include <mutex>
#include <sstream>
#include <utility>

#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <boost/property_tree/json_parser.hpp>
#include <valhalla/exceptions.h>
#include <valhalla/tyr/actor.h>

#include "RoutingData/RoutingData.h"
#include "RoutingProvider.h"

namespace AutoTourGenerator {
namespace {

constexpr auto REQUEST_TIMEOUT = std::chrono::minutes { 3 };
constexpr auto LOCK_POLL = std::chrono::milliseconds { 100 };
std::timed_mutex graphMutex;

// Polyline6 stores signed deltas as five-bit groups with a continuation bit.
constexpr auto POLYLINE_SCALE = 1'000'000.;
constexpr auto ASCII_OFFSET = 63;
constexpr auto PAYLOAD_BITS = 5;
constexpr auto CONTINUATION_BIT = 1 << PAYLOAD_BITS;
constexpr auto PAYLOAD_MASK = CONTINUATION_BIT - 1;
constexpr auto MAX_CHUNK = CONTINUATION_BIT | PAYLOAD_MASK;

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

// Each leg shape is a delta-encoded polyline with six decimal places.
std::vector<QGeoCoordinate> DecodeShape(const QByteArray & bytes)
{
    qsizetype offset = 0;
    auto readDelta = [&](int64_t & value) {
        uint64_t encoded = 0;
        for (int shift = 0; shift < std::numeric_limits<uint32_t>::digits && offset < bytes.size(); shift += PAYLOAD_BITS)
        {
            const int chunk = bytes.at(offset++) - ASCII_OFFSET;
            if (chunk < 0 || chunk > MAX_CHUNK)
                return false;
            encoded |= static_cast<uint64_t>(chunk & PAYLOAD_MASK) << shift;
            if (chunk < CONTINUATION_BIT)
            {
                const auto magnitude = static_cast<int64_t>(encoded >> 1);
                value += (encoded & 1) ? -magnitude - 1 : magnitude;
                return true;
            }
        }
        return false;
    };

    std::vector<QGeoCoordinate> path;
    int64_t latitude = 0;
    int64_t longitude = 0;
    while (offset < bytes.size())
    {
        if (!readDelta(latitude) || !readDelta(longitude))
            return {};
        const QGeoCoordinate point(latitude / POLYLINE_SCALE, longitude / POLYLINE_SCALE);
        if (!point.isValid())
            return {};
        path.push_back(point);
    }
    return path;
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

struct CancellationException {};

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
    if (tileExtract.isEmpty())
    {
        try
        {
            const auto graph = RoutingData::PrepareRoutingGraph(options.start, future);
            if (!graph)
                return std::unexpected(Error::Cancelled);
            config.put("mjolnir.tile_dir", graph->toStdString());
        }
        catch (const std::exception & e)
        {
            if (future.isCanceled())
                return std::unexpected(Error::Cancelled);
            qWarning() << "Walking map preparation failed" << e.what();
            return std::unexpected(Error::MissingRoutingData);
        }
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

    auto points = Waypoints(options, candidates);
    if (options.roundTrip)
        points.pop_back();
    const auto locations = Locations(points);
    const QJsonObject matrixBody {
        { "sources", locations },
        { "targets", locations },
        { "verbose", true      }
    };
    const auto matrixRequest = Request(matrixBody, options.walkingSpeedKmh);
    const auto matrix = ParseMatrix(Response(actor.matrix(matrixRequest, &interrupt)), static_cast<int>(points.size()));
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
        const QJsonObject routeBody {
            { "locations", Locations(Waypoints(options, stops)) },
            { "shape_format", "polyline6" }
        };
        const auto request = Request(routeBody, options.walkingSpeedKmh);
        const auto legs = ParseLegs(Response(actor.route(request, &interrupt)));
        if (!legs)
            return std::unexpected(legs.error());
        const auto route = Validate(options, stops, *legs);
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
