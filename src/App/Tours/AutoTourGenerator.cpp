#include "AutoTourGenerator.h"

#include "App/Models/BaseModel.h"

#include <QCoreApplication>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <unordered_set>
#include <utility>

namespace AutoTourGenerator {
namespace {

constexpr auto GROUP_METRES = 40.;
constexpr auto MIN_METRES_PER_LATITUDE_DEGREE = 110'000.;
constexpr auto LATITUDE_WINDOW = GROUP_METRES / MIN_METRES_PER_LATITUDE_DEGREE;
constexpr auto MAX_SNAP_METRES = 35.;
constexpr auto MAX_LEG_GAP_METRES = 2.;
constexpr auto MIN_LEG_POINTS = 2;
constexpr auto MIN_TIME_COST_SECONDS = 1.;

constexpr auto AGE_REFERENCE_YEAR = 2000.;
constexpr auto FULL_AGE_SCORE_YEARS = 150.;
constexpr auto FULL_TITLE_SCORE_LENGTH = 60.;
constexpr auto FULL_GALLERY_SCORE_EXTRA_PHOTOS = 3.;
constexpr auto FULL_SEPARATION_SCORE_METRES = 200.;
constexpr auto FULL_PERIOD_SCORE_YEARS = 50.;

constexpr auto AGE_WEIGHT = .30;
constexpr auto TITLE_WEIGHT = .15;
constexpr auto GALLERY_WEIGHT = .15;
constexpr auto SEPARATION_WEIGHT = .25;
constexpr auto PERIOD_WEIGHT = .15;

struct RankedPhoto
{
    const HistoricalPhoto * photo;
    double quality;
};

double Quality(const HistoricalPhoto & photo)
{
    const auto age = std::clamp((AGE_REFERENCE_YEAR - photo.year) / FULL_AGE_SCORE_YEARS, 0., 1.);
    const auto titleLength = static_cast<double>(photo.title.trimmed().size());
    return AGE_WEIGHT * age + TITLE_WEIGHT * std::min(1., titleLength / FULL_TITLE_SCORE_LENGTH);
}

double CalculateCandidateScore(const Candidate & candidate, const std::vector<Candidate> & selected)
{
    auto separation = FULL_SEPARATION_SCORE_METRES;
    auto years = FULL_PERIOD_SCORE_YEARS;
    for (const auto & stop : selected)
    {
        separation = std::min(separation, candidate.Location().distanceTo(stop.Location()));
        years = std::min(years, std::abs(static_cast<double>(candidate.photos.front().year) - stop.photos.front().year));
    }
    return candidate.score
         + SEPARATION_WEIGHT * separation / FULL_SEPARATION_SCORE_METRES
         + PERIOD_WEIGHT * years / FULL_PERIOD_SCORE_YEARS;
}

}

std::vector<HistoricalPhoto> Snapshot(const QAbstractItemModel & raw)
{
    std::vector<HistoricalPhoto> photos;
    const auto count = raw.rowCount();
    photos.reserve(count);
    for (auto row = 0; row < count; ++row)
    {
        const auto index = raw.index(row, 0);
        photos.push_back(HistoricalPhoto {
            index.data(BaseModel::Cid).toInt(),
            index.data(BaseModel::Coordinate).value<QGeoCoordinate>(),
            index.data(BaseModel::Title).toString(),
            index.data(BaseModel::Photo).toString(),
            index.data(BaseModel::Thumbnail).toString(),
            index.data(BaseModel::Year).toInt(),
            index.data(BaseModel::Bearing).toInt() });
    }
    return photos;
}

Result<std::vector<Candidate>> Select(const AutoTourOptions & options, std::vector<HistoricalPhoto> photos)
{
    if (false
        || !options.start.isValid()
        || !std::isfinite(options.radiusMetres)
        || options.radiusMetres <= 0
        || !std::isfinite(options.walkingSpeedKmh)
        || options.walkingSpeedKmh <= 0
        || options.minutes <= 0
        || options.explorationSeconds <= 0
        || !std::isfinite(options.reserve)
        || options.reserve < 0
        || options.reserve >= 1
        || options.targetStops < MINIMUM_STOPS
        || (options.firstYear && options.lastYear && options.firstYear > options.lastYear))
        return std::unexpected(Error::InvalidOptions);

    std::vector<RankedPhoto> ranked;
    ranked.reserve(photos.size());
    for (const auto & photo : photos)
    {
        if (false
            || photo.cid <= 0
            || !photo.coords.isValid()
            || photo.year <= 0
            || photo.originalUrl.isEmpty()
            || (options.firstYear && photo.year < *options.firstYear)
            || (options.lastYear && photo.year > *options.lastYear)
            || options.start.distanceTo(photo.coords) > options.radiusMetres)
            continue;
        ranked.push_back({ &photo, Quality(photo) });
    }
    std::ranges::sort(ranked, [](const RankedPhoto & a, const RankedPhoto & b) {
        return a.quality == b.quality ? a.photo->cid < b.photo->cid : a.quality > b.quality;
    });

    std::unordered_set<int> seen;
    seen.reserve(ranked.size());
    std::vector<Candidate> groups;
    for (const auto & entry : ranked)
    {
        const auto & photo = *entry.photo;
        if (!seen.insert(photo.cid).second)
            continue;
        // Keep the best photo as a fixed anchor to avoid transitive clustering.
        auto group = std::ranges::find_if(groups, [&](const Candidate & candidate) {
            // One degree of latitude spans over 110 km. Avoid most great-circle
            // calculations in dense areas, including across the antimeridian.
            return std::abs(candidate.Location().latitude() - photo.coords.latitude()) <= LATITUDE_WINDOW
                && candidate.Location().distanceTo(photo.coords) < GROUP_METRES;
        });
        if (group == groups.end())
            groups.push_back(Candidate { { photo }, entry.quality });
        else
            group->photos.push_back(photo);
    }
    if (groups.size() < MINIMUM_STOPS)
        return std::unexpected(Error::InsufficientPhotos);

    for (auto & group : groups)
    {
        const auto extraPhotos = static_cast<double>(group.photos.size() - 1);
        group.score += GALLERY_WEIGHT * std::min(1., extraPhotos / FULL_GALLERY_SCORE_EXTRA_PHOTOS);
    }

    std::vector<Candidate> shortlist;
    while (!groups.empty() && shortlist.size() < CANDIDATE_LIMIT)
    {
        auto best = groups.begin();
        auto bestScore = -1.;
        for (auto it = groups.begin(); it != groups.end(); ++it)
        {
            const auto score = CalculateCandidateScore(*it, shortlist) / (1 + options.start.distanceTo(it->Location()) / options.radiusMetres);
            if (score > bestScore)
            {
                best = it;
                bestScore = score;
            }
        }
        shortlist.push_back(std::move(*best));
        groups.erase(best);
    }
    return shortlist;
}

Result<std::vector<int>> Optimize(const AutoTourOptions & options, const std::vector<Candidate> & candidates, const Matrix & matrix)
{
    if (matrix.size() != candidates.size() + 1
        || std::ranges::any_of(matrix, [&](const auto & row) { return row.size() != matrix.size(); }))
        return std::unexpected(Error::InvalidResponse);

    std::vector<int> order;
    std::vector<Candidate> selected;
    auto elapsedSeconds = 0.;
    while (std::ssize(order) < options.targetStops)
    {
        auto bestScoreToTimeRatio = 0.;
        auto bestTimeCost = 0.;
        auto best = 0;
        auto position = 0;
        for (auto i = 1; i < std::ssize(matrix); ++i)
        {
            if (std::ranges::contains(order, i))
                continue;
            const auto score = CalculateCandidateScore(candidates[i - 1], selected);
            for (auto j = 0; j <= std::ssize(order); ++j)
            {
                const auto from = j ? order[j - 1] : 0;
                const auto to = j < std::ssize(order) ? order[j] : 0;
                const auto & incoming = matrix[from][i];
                if (!incoming.has_value())
                    continue;
                auto timeCost = incoming->seconds + options.explorationSeconds;
                if (to || options.roundTrip)
                {
                    const auto & outgoing = matrix[i][to];
                    if (!outgoing.has_value())
                        continue;
                    timeCost += outgoing->seconds;
                    if (from != to)
                    {
                        const auto & replaced = matrix[from][to];
                        if (!replaced.has_value())
                            continue;
                        timeCost -= replaced->seconds;
                    }
                }
                if (elapsedSeconds + timeCost > options.Budget())
                    continue;
                const auto scoreToTimeRatio = score / std::max(MIN_TIME_COST_SECONDS, timeCost);
                if (scoreToTimeRatio > bestScoreToTimeRatio)
                {
                    bestScoreToTimeRatio = scoreToTimeRatio;
                    bestTimeCost = timeCost;
                    best = i;
                    position = j;
                }
            }
        }
        if (!best)
            break;
        elapsedSeconds += bestTimeCost;
        selected.push_back(candidates[best - 1]);
        order.insert(order.begin() + position, best);
    }
    if (std::ssize(order) < MINIMUM_STOPS)
        return std::unexpected(Error::NoFeasibleRoute);
    return order;
}

std::vector<QGeoCoordinate> MatrixLocations(const QGeoCoordinate & start, const std::vector<Candidate> & candidates)
{
    std::vector<QGeoCoordinate> points;
    points.reserve(candidates.size() + 1);
    points.push_back(start);
    for (const auto & candidate : candidates)
        points.push_back(candidate.Location());
    return points;
}

std::vector<QGeoCoordinate> Waypoints(const AutoTourOptions & options, const std::vector<Candidate> & stops)
{
    auto points = MatrixLocations(options.start, stops);
    if (options.roundTrip)
        points.push_back(options.start);
    return points;
}

Result<GeneratedRoute> Validate(const AutoTourOptions & options,
                                const std::vector<Candidate> & stops,
                                const std::vector<QGeoCoordinate> & points,
                                const std::vector<Leg> & legs)
{
    const auto expectedLegs = stops.size() + (options.roundTrip ? 1 : 0);
    if (stops.size() < MINIMUM_STOPS || legs.size() != expectedLegs || points.size() != expectedLegs + 1
        || points.front() != options.start || (options.roundTrip && points.back() != options.start))
        return std::unexpected(Error::InvalidGeometry);
    GeneratedRoute route;
    route.explorationSeconds = static_cast<int>(stops.size()) * options.explorationSeconds;
    for (auto i = 0; i < std::ssize(legs); ++i)
    {
        const auto & [travel, path] = legs[i];
        if (false
            || (i < std::ssize(stops) && points[i + 1] != stops[i].Location())
            || path.size() < MIN_LEG_POINTS
            || !std::ranges::all_of(path, &QGeoCoordinate::isValid)
            || path.front().distanceTo(points[i]) > MAX_SNAP_METRES
            || path.back().distanceTo(points[i + 1]) > MAX_SNAP_METRES
            || (!route.path.empty() && route.path.back().distanceTo(path.front()) > MAX_LEG_GAP_METRES)
            || !std::isfinite(travel.seconds)
            || !std::isfinite(travel.metres)
            || travel.seconds < 0
            || travel.metres < 0)
            return std::unexpected(Error::InvalidGeometry);
        route.walking.seconds += travel.seconds;
        route.walking.metres += travel.metres;
        route.path.insert(route.path.end(), path.begin(), path.end());
    }
    if (route.walking.metres <= 0 || route.walking.seconds <= 0)
        return std::unexpected(Error::InvalidGeometry);
    if (false
        || route.walking.metres > options.MaxWalkingDistanceMetres()
        || route.walking.seconds > std::numeric_limits<int>::max() - route.explorationSeconds
        || route.EstimatedSeconds() > options.Budget())
        return std::unexpected(Error::OverBudget);
    route.stops = stops;
    return route;
}

DisplayTour ToDisplayTour(const GeneratedRoute & route)
{
    DisplayTour tour;
    tour.id = "local-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    tour.generated = true;
    tour.purchaseInfo.paid = false;
    tour.title = QCoreApplication::translate("HistoricalWalk", "Historical walk");
    tour.description = QCoreApplication::translate("HistoricalWalk", "Explore historical photographs on foot.");
    tour.distance = qRound(route.walking.metres);
    tour.estimatedSeconds = route.EstimatedSeconds();
    tour.tourPath.assign(route.path.begin(), route.path.end());
    for (const auto & candidate : route.stops)
    {
        DisplayTourStop stop;
        stop.sequenceNumber = ++tour.stopCount;
        stop.photos.assign(candidate.photos.begin(), candidate.photos.end());
        const auto & first = stop.photos.front();
        stop.coords = first.coords;
        stop.title = first.title.isEmpty() ? QCoreApplication::translate("HistoricalWalk", "Stop %1").arg(stop.sequenceNumber) : first.title;
        stop.description = QCoreApplication::translate("HistoricalWalk", "%1").arg(first.year);
        for (const auto & photo : candidate.photos)
        {
            stop.imageUrls.append(photo.originalUrl);
            if (!tour.firstYear || photo.year < tour.firstYear)
                tour.firstYear = photo.year;
            tour.lastYear = std::max(tour.lastYear, photo.year);
        }
        tour.stops.append(stop);
    }
    if (!tour.stops.empty())
        tour.imageUrl = tour.stops.front().imageUrls.front();
    return tour;
}

}
