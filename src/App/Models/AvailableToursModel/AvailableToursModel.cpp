#include "AvailableToursModel.h"

#include <QtCore/qfloat16.h>
#include <cassert>
#include <format>

#include <QGeoCoordinate>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrlQuery>

#include "glog/logging.h"

#include "App/Tours/DisplayTours.h"

#ifdef QT_DEBUG
    #include "App/Models/TourDraftsModel/TourDraftsModel.h"
#endif

namespace {
constexpr auto URL = "https://pastviewer.com/api/v1/tours";
}

struct AvailableToursModel::Impl
{
    QNetworkAccessManager networkManager {};
    std::vector<DisplayTour> tours;
};

AvailableToursModel::AvailableToursModel(QObject * parent)
    : QAbstractListModel(parent)
    , m_impl(std::make_unique<Impl>())
{
    connect(&m_impl->networkManager, &QNetworkAccessManager::finished, this, &AvailableToursModel::OnNetworkReplyFinished);
    Update();
}

AvailableToursModel::~AvailableToursModel() = default;

void AvailableToursModel::OnNetworkReplyFinished(QNetworkReply * reply)
{
    if (reply->error())
    {
        LOG(ERROR) << std::format("Error occured when requested tour list: {}", reply->errorString().toStdString());
        reply->deleteLater();
        return;
    }

    LOG(INFO) << "Reply success";
    const auto body = reply->readAll();
    reply->deleteLater();

    QJsonParseError parserError;
    const auto jsonDoc = QJsonDocument::fromJson(body, &parserError);
    if (parserError.error != QJsonParseError::NoError)
    {
        LOG(WARNING) << "Failed to parse JSON with error" << parserError.errorString().toStdString();
        return;
    }

    const auto root = jsonDoc.object();
    const auto items = root.value("items").toArray();
    // The model is yet small, we can afford to reload it for now
    beginResetModel();
    m_impl->tours.clear();
    for (const auto & item : items)
    {
        const auto itemObj = item.toObject();
        const auto pathObj = itemObj.value("path").toObject();
        const auto pathCoords = pathObj.value("coords").toArray();
        QList<QGeoCoordinate> tourPath;
        tourPath.reserve(pathCoords.size());
        std::ranges::transform(pathCoords, std::back_inserter(tourPath), [&](decltype(pathCoords)::const_reference item) -> QGeoCoordinate {
            const auto itemObj = item.toObject();
            const auto lat = itemObj.value("latitude").toDouble();
            const auto lon = itemObj.value("longitude").toDouble();
            return { lat, lon };
        });

        const auto stops = itemObj.value("stops").toArray();
        QList<DisplayTourStop> tourStops;
        tourStops.reserve(stops.size());
        std::ranges::transform(stops, std::back_inserter(tourStops), [&, sequenceNumber = 0](decltype(stops)::const_reference item) mutable -> DisplayTourStop {
            const auto itemObj = item.toObject();

            const auto coordsObj = itemObj.value("coords").toObject();
            const auto lat = coordsObj.value("latitude").toDouble();
            const auto lon = coordsObj.value("longitude").toDouble();

            QStringList imageUrls;
            if (itemObj.value("imageUrls").isArray())
            {
                for (const auto & urlValue : itemObj.value("imageUrls").toArray())
                    imageUrls.append(urlValue.toString());
            }
            else
            {
                const auto singular = itemObj.value("imageUrl").toString();
                if (!singular.isEmpty())
                    imageUrls.append(singular);
            }

            return {
                .sequenceNumber = ++sequenceNumber,
                .title = itemObj.value("title").toString(),
                .description = itemObj.value("description").toString(),
                .imageUrls = imageUrls,
                .audioUrl = itemObj.value("audioUrl").toString(),
                .coords = { lat, lon },
            };
        });

        const auto purchaseInfoObj = itemObj.value("purchase").toObject();
        m_impl->tours.push_back({
            .id = itemObj.value("id").toString(),
            .title = itemObj.value("title").toString(),
            .description = itemObj.value("description").toString(),
            .imageUrl = itemObj.value("imageUrl").toString(),
            .distance = qRound(itemObj.value("distance").toDouble()),
            .stopCount = itemObj.value("stopCount").toInt(),
            .stops = tourStops,
            .lang = itemObj.value("lang").toString(),
            .purchaseInfo = {
                             .paid = purchaseInfoObj.value("paid").toBool(),
                             .appleId = purchaseInfoObj.value("appleProductId").toString(),
                             .googleId = purchaseInfoObj.value("googleProductId").toString(),
                             },
            .tourPath = tourPath
        });
    }
    endResetModel();
}

#ifdef QT_DEBUG
void AvailableToursModel::LoadDraftPreviews(const QString & directory)
{
    QList<DisplayTour> previews;
    for (const auto & draft : TourDraftsModel::ReadDrafts(directory))
    {
        if (draft.stops.isEmpty())
            continue;

        DisplayTour preview;
        preview.id = QStringLiteral("draft_%1").arg(draft.id);
        preview.title = draft.title;
        preview.description = draft.description;
        preview.imageUrl = draft.localImagePath.toString();
        preview.tourPath = draft.tourPath;
        preview.distance = qRound(draft.distance);
        preview.lang = draft.lang;
        for (const auto & stop : draft.stops)
        {
            DisplayTourStop item;
            item.sequenceNumber = ++preview.stopCount;
            item.title = stop.title;
            item.description = stop.description;
            item.coords = stop.coords;
            item.audioUrl = stop.localAudioPath.toString();
            for (const auto & url : stop.localImagePaths)
                item.imageUrls.append(url.toString());
            preview.stops.append(std::move(item));
        }
        previews.append(std::move(preview));
    }
    beginResetModel();
    m_draftPreviews = std::move(previews);
    endResetModel();
}
#endif

void AvailableToursModel::Update()
{
    QNetworkRequest request({ URL });
    m_impl->networkManager.get(request);
}

int AvailableToursModel::rowCount(const QModelIndex & parent) const
{
    if (parent.isValid())
        return 0;
    auto count = static_cast<int>(m_impl->tours.size());
#ifdef QT_DEBUG
    count += static_cast<int>(m_draftPreviews.size());
#endif
    return count;
}

QVariant AvailableToursModel::data(const QModelIndex & index, int role) const
{
    if (!index.isValid() || index.row() >= rowCount())
        return {};

#ifdef QT_DEBUG
    const auto isDraft = index.row() < m_draftPreviews.size();
    const auto & tour = isDraft ? m_draftPreviews.at(index.row()) : m_impl->tours.at(index.row() - m_draftPreviews.size());
#else
    constexpr bool isDraft = false;
    const auto & tour = m_impl->tours.at(index.row());
#endif
    switch (role)
    {
        case IsDraft:
            return isDraft;
        case Title:
            return tour.title;
        case Description:
            return tour.description;
        case ImageUrl:
            return tour.imageUrl;
        case Distance:
            return tour.distance;
        case StopCount:
            return tour.stopCount;
        case Stops:
            return QVariant::fromValue(tour.stops);
        case TourObj:
            return QVariant::fromValue(tour);
        case Lang:
            return tour.lang;
        default:
            assert(false && "unknown role");
    }
    return {};
}

QHash<int, QByteArray> AvailableToursModel::roleNames() const
{
#define ROLENAME(NAME)     \
    {                      \
        Roles::NAME, #NAME \
    }
    return {
        ROLENAME(Title),
        ROLENAME(Description),
        ROLENAME(ImageUrl),
        ROLENAME(Distance),
        ROLENAME(StopCount),
        ROLENAME(Stops),
        ROLENAME(TourObj),
        ROLENAME(Lang),
        ROLENAME(IsDraft),
    };
#undef ROLENAME
}
