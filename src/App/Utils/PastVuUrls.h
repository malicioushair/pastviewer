#pragma once

#include <QString>
#include <QUrl>

class QGeoRectangle;

namespace PastVuUrls {

QUrl GetPhotosByBoundsRequest(const QGeoRectangle & viewport);
QString OriginalImage(const QString & file);
QString ThumbnailImage(const QString & file);

}
