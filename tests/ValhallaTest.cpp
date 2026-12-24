#include <valhalla/worker.h>

#include <gtest/gtest.h>

TEST(Valhalla, ParsesWalkingMatrixWithoutNetworkOrTiles)
{
    valhalla::Api request;
    valhalla::ParseApi(R"({
        "costing": "pedestrian",
        "sources": [{"lat": 44.81625, "lon": 20.46040}],
        "targets": [{"lat": 44.81707, "lon": 20.45953}]
    })", valhalla::Options::sources_to_targets, request);

    const auto & options = request.options();
    EXPECT_EQ(options.costing_type(), valhalla::Costing::pedestrian);
    EXPECT_EQ(options.sources_size(), 1);
    EXPECT_EQ(options.targets_size(), 1);
}
