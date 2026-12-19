#include "RoutingProvider.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QTimer>

#include <chrono>
#include <limits>
#include <utility>

namespace AutoTourGenerator {
namespace {

constexpr auto REQUEST_TIMEOUT = std::chrono::seconds { 15 };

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
    auto readDelta = [&](qint64 & value) {
        quint64 encoded = 0;
        for (int shift = 0; shift < std::numeric_limits<quint32>::digits && offset < bytes.size(); shift += PAYLOAD_BITS)
        {
            const int chunk = bytes.at(offset++) - ASCII_OFFSET;
            if (chunk < 0 || chunk > MAX_CHUNK)
                return false;
            encoded |= quint64(chunk & PAYLOAD_MASK) << shift;
            if (chunk < CONTINUATION_BIT)
            {
                const auto magnitude = qint64(encoded >> 1);
                value += (encoded & 1) ? -magnitude - 1 : magnitude;
                return true;
            }
        }
        return false;
    };

    std::vector<QGeoCoordinate> path;
    qint64 latitude = 0;
    qint64 longitude = 0;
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

}

struct RoutingProvider::Impl
{
    void Generate(const AutoTourOptions & options, const QAbstractItemModel & raw, Callback completion);
    void Cancel();
    void Post(const QUrl & endpoint, QJsonObject body, std::function<void(QJsonObject)> success);
    void RequestRoute();
    void Finish(Result<DisplayTour> result);

    QObject & context;
    QNetworkAccessManager & m_network;
    QUrl m_baseUrl;
    QPointer<QNetworkReply> m_reply;
    AutoTourOptions m_options;
    std::vector<Candidate> m_stops;
    Callback m_completion;
};

QUrl RoutingProvider::DefaultBaseUrl()
{
#ifdef ROUTING_PROVIDER_URL
    return QUrl(QStringLiteral(ROUTING_PROVIDER_URL));
#else
    return {};
#endif
}

RoutingProvider::RoutingProvider(QNetworkAccessManager & network, QUrl baseUrl, QObject * parent)
    : QObject(parent)
    , m_impl(std::make_unique<Impl>(*this, network, std::move(baseUrl)))
{
}

RoutingProvider::~RoutingProvider()
{
    Cancel();
}

void RoutingProvider::Generate(const AutoTourOptions & options, const QAbstractItemModel & rawModel, Callback callback)
{
    m_impl->Generate(options, rawModel, std::move(callback));
}

void RoutingProvider::Cancel()
{
    m_impl->Cancel();
}

void RoutingProvider::Impl::Cancel()
{
    m_completion = {};
    if (auto reply = std::exchange(m_reply, {}))
        reply->abort();
}

void RoutingProvider::Impl::Finish(Result<DisplayTour> result)
{
    auto completion = std::exchange(m_completion, {});
    if (completion)
        completion(std::move(result));
}

void RoutingProvider::Impl::Post(const QUrl & endpoint, QJsonObject body, std::function<void(QJsonObject)> success)
{
    body.insert("costing", "pedestrian");
    body.insert("units", "kilometers");
    QJsonObject pedestrian;
    pedestrian.insert("walking_speed", m_options.walkingSpeedKmh);
    QJsonObject costingOptions;
    costingOptions.insert("pedestrian", pedestrian);
    body.insert("costing_options", costingOptions);
    QNetworkRequest request(endpoint);
    request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    auto * reply = m_network.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    m_reply = reply;
    QObject::connect(reply, &QNetworkReply::finished, reply, &QObject::deleteLater);
    QObject::connect(reply, &QNetworkReply::finished, &context, [this, reply, success = std::move(success)] {
        if (reply != m_reply)
            return;
        m_reply.clear();
        if (reply->error() != QNetworkReply::NoError)
            return Finish(std::unexpected(reply->error() == QNetworkReply::TimeoutError ? Error::Timeout : Error::Network));
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (!doc.isObject())
            return Finish(std::unexpected(Error::InvalidResponse));
        success(doc.object());
    });
    QTimer::singleShot(REQUEST_TIMEOUT, &context, [this, pending = QPointer(reply)] {
        if (!pending || pending != m_reply)
            return;
        m_reply.clear();
        pending->abort();
        Finish(std::unexpected(Error::Timeout));
    });
}

void RoutingProvider::Impl::Generate(const AutoTourOptions & options, const QAbstractItemModel & raw, Callback completion)
{
    Cancel();
    m_options = options;
    m_completion = std::move(completion);
    if (!m_baseUrl.isValid() || m_baseUrl.host().isEmpty())
        return Finish(std::unexpected(Error::MissingRoutingEndpoint));
    auto candidates = Select(options, Snapshot(raw));
    if (!candidates)
        return Finish(std::unexpected(candidates.error()));
    m_stops = std::move(*candidates);
    auto points = Waypoints(options, m_stops);
    if (options.roundTrip)
        points.pop_back();
    const auto locations = Locations(points);
    QJsonObject request;
    request.insert("sources", locations);
    request.insert("targets", locations);
    request.insert("verbose", true);
    const auto endpoint = m_baseUrl.resolved(QUrl("/sources_to_targets"));
    Post(endpoint, request, [this](const QJsonObject & response) {
        const auto matrix = ParseMatrix(response, int(m_stops.size()) + 1);
        if (!matrix)
            return Finish(std::unexpected(matrix.error()));
        const auto order = Optimize(m_options, m_stops, *matrix);
        if (!order)
            return Finish(std::unexpected(order.error()));
        std::vector<Candidate> ordered;
        ordered.reserve(order->size());
        for (int index : *order)
            ordered.push_back(std::move(m_stops[index - 1]));
        m_stops = std::move(ordered);
        RequestRoute();
    });
}

void RoutingProvider::Impl::RequestRoute()
{
    QJsonObject request;
    request.insert("locations", Locations(Waypoints(m_options, m_stops)));
    request.insert("shape_format", "polyline6");
    const auto endpoint = m_baseUrl.resolved(QUrl("/route"));
    Post(endpoint, request, [this](const QJsonObject & response) {
        const auto trip = response.value("trip").toObject();
        if (trip.value("units").toString() != "kilometers" || !trip.value("legs").isArray())
            return Finish(std::unexpected(Error::InvalidResponse));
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
        const auto route = Validate(m_options, m_stops, legs);
        if (!route && route.error() == Error::OverBudget && m_stops.size() > MINIMUM_STOPS)
        {
            m_stops.pop_back();
            return RequestRoute();
        }
        if (!route)
            return Finish(std::unexpected(route.error()));
        Finish(ToDisplayTour(*route));
    });
}

}
