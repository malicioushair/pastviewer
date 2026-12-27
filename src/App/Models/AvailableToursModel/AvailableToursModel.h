#pragma once

#include <memory>

#include <QAbstractListModel>
#include <QGeoCoordinate>

#ifdef QT_DEBUG
    #include "App/Tours/DisplayTours.h"
#endif

class QNetworkReply;

class AvailableToursModel
    : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles
    {
        Title = Qt::UserRole + 1,
        Description,
        ImageUrl,
        Distance,
        StopCount,
        Stops,
        TourObj,
        Lang,
        IsDraft,
    };

    explicit AvailableToursModel(QObject * parent = nullptr);
    ~AvailableToursModel();

public: // QAbstractListModel
    int rowCount(const QModelIndex & parent = {}) const override;
    QVariant data(const QModelIndex & index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

public:
    void Update();
#ifdef QT_DEBUG
    void LoadDraftPreviews(const QString & directory);
#endif

private:
    void OnNetworkReplyFinished(QNetworkReply * reply);

private:
#ifdef QT_DEBUG
    QList<DisplayTour> m_draftPreviews;
#endif
    struct Impl;
    std::unique_ptr<Impl> m_impl;
};