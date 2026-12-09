#include "PastVuUrls.h"

#include <QGeoRectangle>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

namespace {

QJsonArray Coordinate(const QGeoCoordinate & coordinate)
{
    return { coordinate.longitude(), coordinate.latitude() };
}

}

namespace PastVuUrls {

QUrl GetPhotosByBoundsRequest(const QGeoRectangle & viewport)
{
    QJsonArray ring;
    ring.append(Coordinate(viewport.topLeft()));
    ring.append(Coordinate(viewport.bottomLeft()));
    ring.append(Coordinate(viewport.bottomRight()));
    ring.append(Coordinate(viewport.topRight()));
    ring.append(Coordinate(viewport.topLeft()));

    QJsonObject geometry;
    geometry.insert("type", "Polygon");
    geometry.insert("coordinates", QJsonArray { QJsonValue { ring } });

    QJsonObject params;
    params.insert("z", 17);
    params.insert("geometry", geometry);
    params.insert("localWork", 1);

    QUrlQuery query;
    query.addQueryItem("method", "photo.getByBounds");
    query.addQueryItem("params", QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact)));

    QUrl url { "https://api.pastvu.com/api2" };
    url.setQuery(query);
    return url;
}

QString OriginalImage(const QString & file)
{
    return "https://img.pastvu.com/a/" + file;
}

QString ThumbnailImage(const QString & file)
{
    return "https://img.pastvu.com/h/" + file;
}

}
