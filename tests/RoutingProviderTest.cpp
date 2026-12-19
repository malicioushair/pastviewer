#include "App/Controllers/AutoTourController/AutoTourController.h"
#include "App/Tours/RoutingProvider.h"
#include "App/Models/BaseModel.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QStandardItemModel>

#include <cstring>
#include <gtest/gtest.h>

namespace {
using namespace AutoTourGenerator;

class Reply final : public QNetworkReply
{
public:
    explicit Reply(QObject * parent)
        : QNetworkReply(parent)
    {
        open(ReadOnly | Unbuffered);
    }

    void Complete(QByteArray bytes, NetworkError error = NoError)
    {
        body = std::move(bytes);
        if (error != NoError)
            setError(error, "test");
        setFinished(true);
        emit finished();
    }

    void abort() override
    {
        aborted = true;
    }

    bool aborted {};
    QByteArray body;

    qint64 readData(char * data, qint64 size) override
    {
        const auto count = std::min<qint64>(size, body.size());
        if (!count)
            return -1;
        std::memcpy(data, body.constData(), count);
        body.remove(0, count);
        return count;
    }
};

class Network final : public QNetworkAccessManager
{
public:
    QList<Reply *> replies;
    QList<QJsonObject> requests;
    QList<QUrl> urls;

    QNetworkReply * createRequest(Operation op, const QNetworkRequest & request, QIODevice * data) override
    {
        EXPECT_EQ(op, PostOperation);
        urls.append(request.url());
        EXPECT_FALSE(request.hasRawHeader("Authorization"));
        EXPECT_FALSE(request.url().hasQuery());
        requests.append(QJsonDocument::fromJson(data->readAll()).object());
        replies.append(new Reply(this));
        return replies.last();
    }
};

class RoutingProviderTest : public testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        static int argc = 1;
        static char name[] = "PastViewerTests";
        static char * argv[] = { name, nullptr };
        if (!QCoreApplication::instance())
            new QCoreApplication(argc, argv);
    }

    void SetUp() override
    {
        for (int i = 1; i <= 5; ++i)
        {
            auto * item = new QStandardItem("test");
            item->setData(i, BaseModel::Cid);
            item->setData(QVariant::fromValue(QGeoCoordinate(44.81, 20.46 + .001 * i)), BaseModel::Coordinate);
            item->setData(1910, BaseModel::Year);
            item->setData("https://img.pastvu.com/a/test", BaseModel::Photo);
            item->setData(90, BaseModel::Bearing);
            raw.appendRow(item);
        }
    }

    void Generate()
    {
        provider.Generate({
                              .start = { 44.81, 20.46 }
        },
            raw,
            [this](auto result) { results.append(result); });
    }

    void MatrixReply()
    {
        const auto points = network.requests.last().value("sources").toArray();
        ASSERT_EQ(points.size(), 6);
        QJsonArray rows;
        for (const auto & from : points)
        {
            QJsonArray row;
            for (const auto & to : points)
            {
                const auto delta = to.toObject().value("lon").toDouble() - from.toObject().value("lon").toDouble();
                if (std::abs(delta - .001) < .00001)
                    row.append(QJsonObject {
                        { "time",     80  },
                        { "distance", .09 }
                    });
                else
                    row.append(QJsonValue::Null);
            }
            rows.append(row);
        }
        network.replies.last()->Complete(QJsonDocument(QJsonObject {
                                                           { "sources_to_targets", rows }
        })
                .toJson());
    }

    void RouteReply(int count, int seconds, double legKilometres = .09)
    {
        const QStringList shapes { "_p~mtA_}w_f@?o}@", "_p~mtAo{y_f@?o}@", "_p~mtA_z{_f@?o}@", "_p~mtAox}_f@?o}@", "_p~mtA_w_`f@?o}@" };
        QJsonArray legs;
        for (int i = 0; i < count; ++i)
        {
            QJsonObject summary {
                { "time",   seconds },
                { "length", legKilometres }
            };
            legs.append(QJsonObject {
                { "summary", summary   },
                { "shape",   shapes[i] }
            });
        }
        const QJsonObject trip {
            { "units", "kilometers" },
            { "legs",  legs         }
        };
        network.replies.last()->Complete(QJsonDocument(QJsonObject {
                                                           { "trip", trip }
        })
                .toJson());
    }

    Network network;
    QStandardItemModel raw;
    RoutingProvider provider { network, QUrl("http://127.0.0.1:8002") };
    QList<Result<DisplayTour>> results;
};

TEST_F(RoutingProviderTest, LocalRoutingUsesEndpointsWithoutCredentials)
{
    Generate();
    ASSERT_EQ(network.urls.size(), 1);
    EXPECT_EQ(network.urls.last(), QUrl("http://127.0.0.1:8002/sources_to_targets"));
    MatrixReply();
    ASSERT_EQ(network.urls.size(), 2);
    EXPECT_EQ(network.urls.last(), QUrl("http://127.0.0.1:8002/route"));
    RouteReply(5, 180);
    ASSERT_EQ(results.size(), 1);
    EXPECT_TRUE(results.first());
}

TEST_F(RoutingProviderTest, GeneratesFromSnapshotAndRetriesOverBudgetRoute)
{
    Generate();
    raw.clear();
    EXPECT_EQ(network.requests.first().value("costing").toString(), "pedestrian");
    MatrixReply();
    ASSERT_EQ(network.requests.size(), 2);
    EXPECT_EQ(network.requests.last().value("locations").toArray().size(), 6);
    RouteReply(5, 220);
    ASSERT_EQ(network.requests.size(), 3);
    EXPECT_EQ(network.requests.last().value("locations").toArray().size(), 5);
    RouteReply(4, 220);
    ASSERT_EQ(results.size(), 1);
    ASSERT_TRUE(results.first());
    EXPECT_EQ(results.first()->distance, 360);
    EXPECT_EQ(results.first()->estimatedSeconds, 1360);
    EXPECT_EQ(results.first()->stops.last().photos.first().bearing, 90);
    EXPECT_EQ(results.first()->tourPath.back(), QGeoCoordinate(44.81, 20.464));
}

TEST_F(RoutingProviderTest, RetriesWhenOnlyTotalDistanceExceedsBudget)
{
    Generate();
    MatrixReply();
    RouteReply(5, 180, .4);
    ASSERT_EQ(network.requests.size(), 3);
    EXPECT_TRUE(results.empty());
    EXPECT_EQ(network.requests.last().value("locations").toArray().size(), 5);
    RouteReply(4, 180, .4);
    ASSERT_EQ(results.size(), 1);
    ASSERT_TRUE(results.first());
    EXPECT_EQ(results.first()->stopCount, 4);
    EXPECT_EQ(results.first()->distance, 1600);
}

TEST_F(RoutingProviderTest, IgnoresCancelledAndReplacedReplies)
{
    Generate();
    Generate();
    EXPECT_TRUE(network.replies.first()->aborted);
    network.replies.first()->Complete("bad json");
    MatrixReply();
    provider.Cancel();
    EXPECT_TRUE(network.replies.last()->aborted);
    network.replies.last()->Complete("bad json");
    EXPECT_TRUE(results.empty());
}

TEST_F(RoutingProviderTest, DestroyingProviderAbortsPendingRouteAndIgnoresLateReply)
{
    {
        RoutingProvider temporary(network, QUrl("http://127.0.0.1:8002"));
        temporary.Generate({ .start = { 44.81, 20.46 } }, raw, [this](auto result) { results.append(result); });
        MatrixReply();
        ASSERT_EQ(network.replies.size(), 2);
    }
    EXPECT_TRUE(network.replies.last()->aborted);
    network.replies.last()->Complete("late reply");
    EXPECT_TRUE(results.empty());
}

TEST_F(RoutingProviderTest, ReportsNetworkTimeoutAndMalformedData)
{
    Generate();
    network.replies.last()->Complete({}, QNetworkReply::HostNotFoundError);
    Generate();
    network.replies.last()->Complete({}, QNetworkReply::TimeoutError);
    Generate();
    network.replies.last()->Complete("{}");
    Generate();
    MatrixReply();
    network.replies.last()->Complete("bad json");
    ASSERT_EQ(results.size(), 4);
    EXPECT_EQ(results[0].error(), Error::Network);
    EXPECT_EQ(results[1].error(), Error::Timeout);
    EXPECT_EQ(results[2].error(), Error::InvalidResponse);
    EXPECT_EQ(results[3].error(), Error::InvalidResponse);
}

TEST_F(RoutingProviderTest, RequiresRoutingEndpointBeforeSendingCoordinates)
{
    RoutingProvider unconfigured(network);
    unconfigured.Generate({
                              .start = { 44.81, 20.46 }
    },
        raw,
        [this](auto result) { results.append(result); });
    ASSERT_EQ(results.size(), 1);
    EXPECT_EQ(results.first().error(), Error::MissingRoutingEndpoint);
    EXPECT_TRUE(network.requests.empty());
}

TEST_F(RoutingProviderTest, GeneratesFiveStopsThroughPastVuParserWithoutChangingSelection)
{
    BaseModel model(nullptr);
    auto * reply = new Reply(&model);
    reply->Complete(R"({"result":{"photos":[
        {"cid":1,"geo":[44.81,20.461],"title":"A","file":"1.jpg","year":1900,"dir":"ne"},
        {"cid":2,"geo":[44.81,20.462],"title":"B","file":"2.jpg","year":1910,"dir":"ne"},
        {"cid":3,"geo":[44.81,20.463],"title":"C","file":"3.jpg","year":1920,"dir":"ne"},
        {"cid":4,"geo":[44.81,20.464],"title":"D","file":"4.jpg","year":1930,"dir":"ne"},
        {"cid":5,"geo":[44.81,20.465],"title":"E","file":"5.jpg","year":1940,"dir":"ne"}
    ]}})");
    ASSERT_TRUE(QMetaObject::invokeMethod(&model, "OnNetworkReplyFinished", Qt::DirectConnection, Q_ARG(QNetworkReply *, reply)));
    ASSERT_EQ(model.rowCount(), 5);
    model.setData(model.index(2), true, BaseModel::Selected);
    provider.Generate({
                          .start = { 44.81, 20.46 }
    },
        model,
        [this](auto result) { results.append(result); });
    MatrixReply();
    ASSERT_EQ(network.requests.size(), 2);
    RouteReply(5, 180);
    ASSERT_EQ(results.size(), 1);
    ASSERT_TRUE(results.first());
    const auto & tour = *results.first();
    EXPECT_EQ(tour.estimatedSeconds, 1500);
    EXPECT_EQ(tour.stopCount, 5);
    EXPECT_EQ(tour.imageUrl, "https://img.pastvu.com/a/1.jpg");
    EXPECT_EQ(tour.stops.last().photos.first().thumbnailUrl, "https://img.pastvu.com/h/5.jpg");
    EXPECT_EQ(tour.stops.last().photos.first().bearing, 45);
    EXPECT_TRUE(model.index(2).data(BaseModel::Selected).toBool());
}

TEST_F(RoutingProviderTest, ControllerCancelsQueuedAndInFlightWalksAndPublishesOnlyLatest)
{
    AutoTourController controller(raw, provider);
    const auto start = QGeoCoordinate(44.81, 20.46);
    controller.Generate(start);
    controller.Cancel();
    QCoreApplication::processEvents();
    EXPECT_TRUE(network.requests.empty());
    EXPECT_EQ(controller.GetState(), AutoTourController::Idle);

    controller.Generate({});
    QCoreApplication::processEvents();
    EXPECT_EQ(controller.GetState(), AutoTourController::Failed);
    EXPECT_FALSE(controller.GetErrorMessage().isEmpty());
    EXPECT_TRUE(network.requests.empty());

    controller.Generate(start);
    QCoreApplication::processEvents();
    ASSERT_EQ(controller.GetState(), AutoTourController::CalculatingRoute);
    controller.Generate(start);
    network.replies.first()->Complete("stale");
    QCoreApplication::processEvents();
    ASSERT_EQ(network.requests.size(), 2);
    MatrixReply();
    RouteReply(5, 180);
    ASSERT_EQ(controller.GetState(), AutoTourController::Ready);
    auto tour = controller.GetGeneratedTour().value<DisplayTour>();
    EXPECT_EQ(tour.stopCount, 5);
    EXPECT_EQ(tour.firstYear, 1910);
    EXPECT_EQ(tour.lastYear, 1910);
    controller.Cancel();
    EXPECT_FALSE(controller.GetGeneratedTour().isValid());
}
}
