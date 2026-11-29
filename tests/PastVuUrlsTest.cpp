#include <gtest/gtest.h>

#include <QGeoCoordinate>
#include <QGeoRectangle>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

#include "App/Utils/PastVuUrls.h"

namespace {

void ExpectCoordinate(const QJsonValue & value, double longitude, double latitude)
{
    const auto coordinate = value.toArray();
    ASSERT_EQ(coordinate.size(), 2);
    EXPECT_DOUBLE_EQ(coordinate.at(0).toDouble(), longitude);
    EXPECT_DOUBLE_EQ(coordinate.at(1).toDouble(), latitude);
}

}

TEST(PastVuUrls, BuildsGetPhotosByBoundsRequest)
{
    const QGeoRectangle viewport {
        QGeoCoordinate { 59.95, 30.25 },
        QGeoCoordinate { 59.90, 30.35 }
    };

    const auto url = PastVuUrls::GetPhotosByBoundsRequest(viewport);
    EXPECT_EQ(url.scheme(), "https");
    EXPECT_EQ(url.host(), "api.pastvu.com");
    EXPECT_EQ(url.path(), "/api2");

    const QUrlQuery query { url };
    EXPECT_EQ(query.queryItems().size(), 2);
    EXPECT_EQ(query.queryItemValue("method"), "photo.getByBounds");

    const auto paramsDocument = QJsonDocument::fromJson(query.queryItemValue("params").toUtf8());
    ASSERT_TRUE(paramsDocument.isObject());
    const auto params = paramsDocument.object();
    EXPECT_EQ(params.value("z").toInt(), 17);
    EXPECT_EQ(params.value("localWork").toInt(), 1);

    const auto geometry = params.value("geometry").toObject();
    EXPECT_EQ(geometry.value("type").toString(), "Polygon");

    const auto rings = geometry.value("coordinates").toArray();
    ASSERT_EQ(rings.size(), 1);
    const auto ring = rings.at(0).toArray();
    ASSERT_EQ(ring.size(), 5);
    ExpectCoordinate(ring.at(0), 30.25, 59.95);
    ExpectCoordinate(ring.at(1), 30.25, 59.90);
    ExpectCoordinate(ring.at(2), 30.35, 59.90);
    ExpectCoordinate(ring.at(3), 30.35, 59.95);
    ExpectCoordinate(ring.at(4), 30.25, 59.95);
}

TEST(PastVuUrls, BuildsImageUrls)
{
    const QString file { "0/7/5/075a42f36f7cb94c94ef5b02043cc06d.jpg" };
    EXPECT_EQ(PastVuUrls::OriginalImage(file), "https://img.pastvu.com/a/" + file);
    EXPECT_EQ(PastVuUrls::ThumbnailImage(file), "https://img.pastvu.com/h/" + file);
}
