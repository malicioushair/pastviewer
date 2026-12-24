#pragma once

#include "DisplayTours.h"
#include "WalkingError.h"

#include <chrono>
#include <cmath>
#include <optional>
#include <vector>

class QAbstractItemModel;

namespace AutoTourGenerator {

using Walking::Error;
using Walking::Result;

inline constexpr auto METRES_PER_KILOMETRE = 1000.;

struct AutoTourOptions
{
    QGeoCoordinate start;
    int minutes { 30 };
    int targetStops { 5 };
    double radiusMetres { 600 };
    double walkingSpeedKmh { 4 };
    int explorationSeconds { 120 };
    double reserve { 0.1 };
    bool roundTrip {};
    std::optional<int> firstYear;
    std::optional<int> lastYear;

    double Budget() const
    {
        const std::chrono::duration<double> requestedSeconds = std::chrono::minutes { minutes };
        return requestedSeconds.count() * (1 - reserve);
    }

    double MaxWalkingDistanceMetres() const
    {
        using Hours = std::chrono::duration<double, std::chrono::hours::period>;
        const Hours budgetHours = std::chrono::duration<double> { Budget() };
        return walkingSpeedKmh * METRES_PER_KILOMETRE * budgetHours.count();
    }
};

struct Candidate
{
    std::vector<HistoricalPhoto> photos;
    double score {};

    const QGeoCoordinate & Location() const
    {
        return photos.front().coords;
    }
};

struct Travel
{
    double seconds {};
    double metres {};
};

using Matrix = std::vector<std::vector<std::optional<Travel>>>;

struct Leg
{
    Travel travel;
    std::vector<QGeoCoordinate> path;
};

struct GeneratedRoute
{
    std::vector<Candidate> stops;
    std::vector<QGeoCoordinate> path;
    Travel walking;
    int explorationSeconds {};

    int EstimatedSeconds() const
    {
        return static_cast<int>(std::ceil(walking.seconds)) + explorationSeconds;
    }
};

inline constexpr auto MINIMUM_STOPS = 2;
inline constexpr auto CANDIDATE_LIMIT = 8;
std::vector<HistoricalPhoto> Snapshot(const QAbstractItemModel & raw);
Result<std::vector<Candidate>> Select(const AutoTourOptions & options, std::vector<HistoricalPhoto> photos);
// Matrix index zero is the start. Returned indices refer to the matrix.
Result<std::vector<int>> Optimize(const AutoTourOptions & options, const std::vector<Candidate> & candidates, const Matrix & matrix);
std::vector<QGeoCoordinate> MatrixLocations(const QGeoCoordinate & start, const std::vector<Candidate> & candidates);
std::vector<QGeoCoordinate> Waypoints(const AutoTourOptions & options, const std::vector<Candidate> & stops);
Result<GeneratedRoute> Validate(const AutoTourOptions & options,
                                const std::vector<Candidate> & stops,
                                const std::vector<QGeoCoordinate> & points,
                                const std::vector<Leg> & legs);
DisplayTour ToDisplayTour(const GeneratedRoute & route);

}
