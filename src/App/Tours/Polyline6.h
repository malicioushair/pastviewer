#pragma once

#include <QByteArrayView>
#include <QGeoCoordinate>

#include <valhalla/midgard/encoded.h>

#include <cstddef>
#include <utility>
#include <vector>

namespace AutoTourGenerator {

inline std::vector<QGeoCoordinate> DecodeShape(QByteArrayView bytes)
{
    // Even a 360-degree longitude delta fits in six five-bit groups at Polyline6 precision.
    static constexpr auto MAX_GROUPS_PER_DELTA = 6;
    static constexpr auto PRECISION = 1e-6;
    auto groups = 0;
    auto deltas = std::size_t { 0 };
    for (const char c : bytes)
    {
        if (c < '?' || c > '~' || ++groups > MAX_GROUPS_PER_DELTA)
            return {};
        if (c < '_') // Final group of a delta.
        {
            ++deltas;
            groups = 0;
        }
    }
    if (groups != 0 || deltas == 0 || deltas % 2 != 0)
        return {};

    using Decoder = valhalla::midgard::Shape5Decoder<std::pair<double, double>>;
    Decoder decoder(bytes.data(), static_cast<std::size_t>(bytes.size()), PRECISION);
    std::vector<QGeoCoordinate> path;
    path.reserve(deltas / 2);
    while (!decoder.empty())
    {
        const auto [longitude, latitude] = decoder.pop();
        if (!path.emplace_back(latitude, longitude).isValid())
            return {};
    }
    return path;
}

}
