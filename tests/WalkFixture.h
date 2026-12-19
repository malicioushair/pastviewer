#pragma once

#include "App/Tours/AutoTourGenerator.h"

// Offline UI fixture, linked only into explicitly enabled Auto QA builds.
inline DisplayTour WalkFixture()
{
    AutoTourGenerator::GeneratedRoute route;
    route.path.push_back(QGeoCoordinate(44.81, 20.46));
    for (int i = 1; i <= 5; ++i)
    {
        const QGeoCoordinate point(44.81, 20.46 + i * .001);
        HistoricalPhoto photo { i, point, QStringLiteral("Fixture stop %1").arg(i), QStringLiteral("qrc:/qt/qml/PastViewer/src/App/qml/resources/postage-stamp.png"), {}, 1900 + i, 90 };
        route.stops.push_back(AutoTourGenerator::Candidate { { photo } });
        route.path.push_back(point);
    }
    route.walking = { 450, 400 };
    route.explorationSeconds = 600;
    return AutoTourGenerator::ToDisplayTour(route);
}
