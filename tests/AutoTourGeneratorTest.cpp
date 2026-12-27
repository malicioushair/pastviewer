#include "App/Tours/AutoTourGenerator.h"
#include "App/Models/TourStopsModel/TourStopsModel.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <gtest/gtest.h>

namespace {
using namespace AutoTourGenerator;
const AutoTourOptions options {
    .start = { 44.81, 20.46 }
};

HistoricalPhoto Photo(int id, int metres, int year = 1920)
{
    return { id, options.start.atDistanceAndAzimuth(metres, 90), "Square", "https://img.pastvu.com/a/test", "thumb", year, 45 };
}

TEST(AutoTourGenerator, RejectsMissingLocationAndSparseCoverage)
{
    EXPECT_EQ(Select({}, {}).error(), Error::InvalidOptions);
    EXPECT_EQ(Select(options, {}).error(), Error::InsufficientPhotos);
    auto invalid = Photo(2, 120);
    invalid.coords = {};
    EXPECT_FALSE(Select(options, { Photo(1, 10), Photo(1, 80), Photo(3, 620), invalid }));
}

TEST(AutoTourGenerator, RejectsNonFiniteAndNonPositiveRadiiAndWalkingSpeeds)
{
    constexpr auto infinity = std::numeric_limits<double>::infinity();
    for (const auto value : { std::numeric_limits<double>::quiet_NaN(), infinity, -infinity, 0., -1. })
    {
        auto config = options;
        config.radiusMetres = value;
        EXPECT_EQ(Select(config, {}).error(), Error::InvalidOptions) << "radius: " << value;

        config = options;
        config.walkingSpeedKmh = value;
        EXPECT_EQ(Select(config, {}).error(), Error::InvalidOptions) << "walking speed: " << value;
    }
}

TEST(AutoTourGenerator, ReserveMustBeFiniteAndInHalfOpenUnitInterval)
{
    auto config = options;
    constexpr auto infinity = std::numeric_limits<double>::infinity();
    for (const auto value : { std::numeric_limits<double>::quiet_NaN(), infinity, -infinity, -0.1, 1., 1.1 })
    {
        config.reserve = value;
        EXPECT_EQ(Select(config, {}).error(), Error::InvalidOptions) << value;
    }
    for (const auto value : { 0., std::nextafter(1., 0.) })
    {
        config.reserve = value;
        EXPECT_TRUE(Select(config, { Photo(1, 50), Photo(2, 150) })) << value;
    }
}

TEST(AutoTourGenerator, AnchorsGroupsFiltersYearsAndRanksDeterministically)
{
    auto config = options;
    config.firstYear = 1900;
    config.lastYear = 1950;
    std::vector<HistoricalPhoto> photos { Photo(1, 10), Photo(2, 40), Photo(3, 70), Photo(4, 200, 1899), Photo(5, 300, 1951) };
    auto result = Select(config, photos);
    ASSERT_TRUE(result);
    ASSERT_EQ(result->size(), 2);
    EXPECT_EQ(result->front().photos.size(), 2);
    EXPECT_GT(result->front().score, result->back().score);
    std::ranges::reverse(photos);
    EXPECT_EQ(Select(config, photos)->front().photos, result->front().photos);
}

TEST(AutoTourGenerator, KeepsBestDuplicateAndAppliesGalleryBonusOnce)
{
    const auto anchor = Photo(2, 50, 1850);
    const auto tied = Photo(3, 52, 1850);
    const auto other = Photo(6, 400, 1850);
    const auto baseline = Select(options, { anchor, other });
    ASSERT_TRUE(baseline);
    const auto stops = Select(options, {
        Photo(2, 250, 1950), tied, Photo(1, 54), anchor, Photo(4, 56), Photo(5, 58), other
    });
    ASSERT_TRUE(stops);
    ASSERT_EQ(stops->size(), 2);
    const auto & gallery = stops->front();
    ASSERT_EQ(gallery.photos.size(), 5);
    EXPECT_EQ(gallery.photos[0], anchor);
    EXPECT_EQ(gallery.photos[1], tied);
    EXPECT_DOUBLE_EQ(gallery.score, baseline->front().score + 0.15);
}

TEST(AutoTourGenerator, UsesDirectedEdgesAndBudgetsReturnAndExploration)
{
    const auto stops = Select(options, { Photo(1, 50), Photo(2, 150), Photo(3, 250) });
    ASSERT_TRUE(stops);
    Matrix matrix(4, std::vector<std::optional<Travel>>(4));
    matrix[0][1] = Travel { 600, 500 };
    matrix[1][2] = Travel { 700, 600 };
    matrix[2][1] = Travel { 20, 15 };
    matrix[1][0] = Travel { 50, 40 };
    matrix[2][0] = Travel { 81, 70 };
    EXPECT_EQ(Optimize(options, *stops, matrix).value(), (std::vector<int> { 1, 2 }));
    auto config = options;
    config.roundTrip = true;
    EXPECT_FALSE(Optimize(config, *stops, matrix));
    matrix[2][0] = Travel { 80, 70 };
    EXPECT_EQ(Optimize(config, *stops, matrix).value(), (std::vector<int> { 1, 2 }));
    EXPECT_FALSE(Optimize(config, *stops, {}));
}

TEST(AutoTourGenerator, OnlyRouteWaypointsIncludeTheReturnToStart)
{
    auto config = options;
    config.roundTrip = true;
    const std::vector<Candidate> stops { { { Photo(1, 50) } }, { { Photo(2, 100) } } };
    const auto matrix = MatrixLocations(config.start, stops);
    EXPECT_EQ(matrix, (std::vector<QGeoCoordinate> { config.start, stops[0].Location(), stops[1].Location() }));
    EXPECT_EQ(Waypoints(options, stops), matrix);

    auto points = Waypoints(config, stops);
    ASSERT_EQ(points.size(), 4);
    EXPECT_EQ(points.back(), config.start);
    const std::vector<Leg> legs {
        { { 45, 50 }, { points[0], points[1] } },
        { { 45, 50 }, { points[1], points[2] } },
        { { 90, 100 }, { points[2], points[3] } }
    };
    EXPECT_TRUE(Validate(config, stops, points, legs));
    EXPECT_EQ(Validate(config, stops, matrix, legs).error(), Error::InvalidGeometry);
    points[1] = points[2];
    EXPECT_EQ(Validate(config, stops, points, legs).error(), Error::InvalidGeometry);
}

TEST(AutoTourGenerator, EnforcesConfiguredDistanceAcrossAllLegs)
{
    EXPECT_DOUBLE_EQ(options.MaxWalkingDistanceMetres(), 1800.);
    auto config = options;
    config.minutes = 20;
    config.walkingSpeedKmh = 3;
    config.reserve = 0.25;
    EXPECT_DOUBLE_EQ(config.MaxWalkingDistanceMetres(), 750.);

    const std::vector<Candidate> stops { { { Photo(1, 375) } }, { { Photo(2, 500) } } };
    const auto points = Waypoints(config, stops);
    std::vector<Leg> legs {
        { { 300, 375 }, { points[0], points[1] } },
        { { 300, 375 }, { points[1], points[2] } }
    };
    EXPECT_TRUE(Validate(config, stops, points, legs));
    legs.back().travel.metres += 1;
    const auto result = Validate(config, stops, points, legs);
    ASSERT_FALSE(result);
    EXPECT_EQ(result.error(), Error::OverBudget);
}

TEST(AutoTourGenerator, RoundsTotalWalkingTimeOnceAtBudgetBoundary)
{
    auto config = options;
    config.minutes = 5;
    config.reserve = 0;
    const std::vector<Candidate> stops { { { Photo(1, 50) } }, { { Photo(2, 100) } } };
    const auto points = Waypoints(config, stops);
    std::vector<Leg> legs {
        { { 30.25, 50 }, { points[0], points[1] } },
        { { 29.5, 50 }, { points[1], points[2] } }
    };
    const auto route = Validate(config, stops, points, legs);
    ASSERT_TRUE(route);
    EXPECT_EQ(route->EstimatedSeconds(), 300);
    EXPECT_EQ(ToDisplayTour(*route).estimatedSeconds, 300);

    legs.back().travel.seconds += 0.5;
    EXPECT_EQ(Validate(config, stops, points, legs).error(), Error::OverBudget);
    legs.back().travel.seconds = std::numeric_limits<double>::max();
    EXPECT_EQ(Validate(config, stops, points, legs).error(), Error::OverBudget);
}

TEST(AutoTourGenerator, ValidatesFinalWalkingRouteAndConvertsToFreeTour)
{
    std::vector<Candidate> stops;
    std::vector<Leg> legs;
    auto previous = options.start;
    for (int i = 1; i <= 5; ++i)
    {
        auto photo = Photo(i, i * 100);
        stops.push_back(Candidate { { photo } });
        legs.push_back(Leg {
            { 190, 210 },
            { previous, previous.atDistanceAndAzimuth(75, 45), photo.coords }
        });
        previous = photo.coords;
    }
    stops.front().photos.push_back(Photo(6, 101, 1935));
    const auto points = Waypoints(options, stops);
    auto route = Validate(options, stops, points, legs);
    ASSERT_TRUE(route);
    auto tour = ToDisplayTour(*route);
    EXPECT_TRUE(tour.generated);
    EXPECT_FALSE(DisplayTour {}.generated);
    EXPECT_FALSE(tour.purchaseInfo.paid);
    EXPECT_NE(tour.id, ToDisplayTour(*route).id);
    EXPECT_EQ(tour.stopCount, 5);
    EXPECT_EQ(tour.distance, 1050);
    EXPECT_EQ(tour.estimatedSeconds, 1550);
    EXPECT_EQ(tour.stops.front().photos.back().year, 1935);
    EXPECT_EQ(tour.stops.front().imageUrls.size(), 2);
    EXPECT_TRUE(tour.stops.front().audioUrl.isEmpty());
    EXPECT_EQ(tour.stops.back().sequenceNumber, 5);
    TourStopsModel model;
    model.SetStops(tour.stops);
    EXPECT_EQ(model.rowCount(), 5);
    legs.back().travel.seconds += 71;
    EXPECT_EQ(Validate(options, stops, points, legs).error(), Error::OverBudget);
    legs.back().path.back() = options.start;
    EXPECT_EQ(Validate(options, stops, points, legs).error(), Error::InvalidGeometry);
}

TEST(AutoTourGenerator, CapsDenseCoverageBeforeRequestingMatrix)
{
    std::vector<HistoricalPhoto> photos;
    for (int i = 1; i <= 1000; ++i)
    {
        auto photo = Photo(i, 0, 1850 + i % 140);
        photo.coords = options.start.atDistanceAndAzimuth(18 * std::sqrt(i), i * 137.5);
        photos.push_back(photo);
    }
    const auto candidates = Select(options, photos);
    ASSERT_TRUE(candidates);
    EXPECT_EQ(candidates->size(), CANDIDATE_LIMIT);
    for (const auto & a : *candidates)
        for (const auto & b : *candidates)
            if (&a != &b)
                EXPECT_GE(a.Location().distanceTo(b.Location()), 40);
}
}
