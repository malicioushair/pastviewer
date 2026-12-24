#include "App/Controllers/AutoTourController/AutoTourController.h"
#include "App/Utils/AppSettings.h"
#include "App/Tours/Polyline6.h"
#include "App/Tours/RoutingProvider.h"
#include "App/Models/BaseModel.h"
#include "RoutingData/Failure.h"
#include "RoutingData/RoutingData.h"

#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QPromise>
#include <QTemporaryDir>
#include <QTimer>
#include <QStandardPaths>
#include <QScopeGuard>
#include <QThreadPool>
#include <QUuid>
#include <QNetworkReply>
#include <QStandardItemModel>

#include <cstring>
#include <filesystem>
#include <gtest/gtest.h>

namespace {
using namespace AutoTourGenerator;

TEST(Polyline6, DecodesLatitudeLongitudeAndSignedDeltas)
{
    const auto points = DecodeShape("svjntA_vx_f@gr@ju@fr@ku@");
    ASSERT_EQ(points.size(), 3);
    EXPECT_DOUBLE_EQ(points[0].latitude(), 44.816250);
    EXPECT_DOUBLE_EQ(points[0].longitude(), 20.460400);
    EXPECT_DOUBLE_EQ(points[1].latitude(), 44.817070);
    EXPECT_DOUBLE_EQ(points[1].longitude(), 20.459530);
    EXPECT_EQ(points[2], points[0]);
}

TEST(Polyline6, AcceptsMaximumCoordinateDeltas)
{
    const auto points = DecodeShape("~fdtjD~niivI_oiivI__tsmT");
    ASSERT_EQ(points.size(), 2);
    EXPECT_EQ(points.front(), QGeoCoordinate(-90, -180));
    EXPECT_EQ(points.back(), QGeoCoordinate(90, 180));
}

TEST(Polyline6, RejectsInvalidEncodingAndCoordinates)
{
    EXPECT_TRUE(DecodeShape("").empty());
    EXPECT_TRUE(DecodeShape(" ??").empty());
    EXPECT_TRUE(DecodeShape("\x7f??").empty());
    EXPECT_TRUE(DecodeShape("???").empty());
    EXPECT_TRUE(DecodeShape("??_").empty());
    EXPECT_TRUE(DecodeShape("______??").empty());
    EXPECT_TRUE(DecodeShape("_keqlD?").empty()); // Latitude 91.
    EXPECT_TRUE(DecodeShape("?_sjfxI").empty()); // Longitude 181.
}

class Reply final : public QNetworkReply
{
public:
    explicit Reply(QObject * parent)
        : QNetworkReply(parent)
    {
        open(ReadOnly | Unbuffered);
    }

    void Complete(QByteArray bytes)
    {
        body = std::move(bytes);
        setFinished(true);
        emit finished();
    }

    void abort() override {}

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

class RoutingProviderTest : public testing::Test
{
protected:
    static void SetUpTestSuite()
    {
        static int argc = 1;
        static char name[] = "PastViewerTests";
        static char * argv[] = { name, nullptr };
        if (QCoreApplication::instance())
            return;
        static QCoreApplication application(argc, argv);
    }

    void SetUp() override
    {
        const QList<QGeoCoordinate> locations {
            { 44.81707, 20.45953 },
            { 44.81802, 20.45712 },
            { 44.81952, 20.45654 },
            { 44.82022, 20.45815 },
            { 44.81863, 20.46097 }
        };
        for (const auto & coordinate : locations)
        {
            auto * item = new QStandardItem("test");
            item->setData(raw.rowCount() + 1, BaseModel::Cid);
            item->setData(QVariant::fromValue(coordinate), BaseModel::Coordinate);
            item->setData(1910, BaseModel::Year);
            item->setData("https://img.pastvu.com/a/test", BaseModel::Photo);
            item->setData(90, BaseModel::Bearing);
            raw.appendRow(item);
        }
    }

    void Generate(RoutingProvider & provider, bool roundTrip = false)
    {
        provider.Generate({ .start = start, .minutes = 60, .roundTrip = roundTrip }, raw, [this](auto result) {
            results.append(std::move(result));
            loop.quit();
        });
    }

    void Wait()
    {
        QTimer::singleShot(std::chrono::seconds(20), &loop, &QEventLoop::quit);
        loop.exec();
    }

    const QGeoCoordinate start { 44.81625, 20.4604 };
    QStandardItemModel raw;
    QEventLoop loop;
    QList<Result<DisplayTour>> results;
    QTemporaryDir directory;
    RoutingProvider missing { directory.filePath("missing.tar") };
};

TEST(RoutingDataErrors, DistinguishesConnectivityFromServerAndTransferErrors)
{
    using RoutingData::DownloadError;
    EXPECT_EQ(DownloadError(QNetworkReply::HostNotFoundError), Error::NetworkUnavailable);
    EXPECT_EQ(DownloadError(QNetworkReply::NetworkSessionFailedError), Error::NetworkUnavailable);
    EXPECT_EQ(DownloadError(QNetworkReply::TemporaryNetworkFailureError), Error::NetworkUnavailable);
    EXPECT_EQ(DownloadError(QNetworkReply::ServiceUnavailableError), Error::DownloadFailed);
    EXPECT_EQ(DownloadError(QNetworkReply::TimeoutError), Error::DownloadFailed);
    // The range guard aborts unrequested full responses even without user cancellation.
    EXPECT_EQ(DownloadError(QNetworkReply::OperationCanceledError), Error::DownloadFailed);
}

TEST(RoutingDataErrors, OnlyReportsDiskFullForKnownStorageFailures)
{
    const std::system_error full(std::make_error_code(std::errc::no_space_on_device));
    const std::system_error denied(std::make_error_code(std::errc::permission_denied));
    EXPECT_EQ(RoutingData::ProcessingError(full, Error::InvalidRoutingData), Error::InsufficientStorage);
    EXPECT_EQ(RoutingData::ProcessingError(full, Error::GraphBuildFailed), Error::InsufficientStorage);
    EXPECT_EQ(RoutingData::ProcessingError(denied, Error::GraphBuildFailed), Error::GraphBuildFailed);
    EXPECT_EQ(RoutingData::ProcessingError(std::runtime_error("bad checksum"), Error::InvalidRoutingData), Error::InvalidRoutingData);
}

TEST_F(RoutingProviderTest, ReportsMissingArchive)
{
    Generate(missing);
    Wait();
    ASSERT_EQ(results.size(), 1);
    ASSERT_FALSE(results.front());
    EXPECT_EQ(results.front().error(), Error::MissingRoutingData);
}

TEST_F(RoutingProviderTest, CacheLimitDefaultsTo500MBAndPersistsZero)
{
    const auto path = directory.filePath("settings.ini");
    {
        QSettings settings(path, QSettings::IniFormat);
        EXPECT_EQ(AppSettings::CacheSizeMB(settings), 500);
        settings.setValue(AppSettings::CACHE_SIZE_KEY, 2000);
        EXPECT_EQ(AppSettings::CacheSizeMB(settings), 2000);
        for (const auto invalid : { -50, 1, 2050 })
        {
            settings.setValue(AppSettings::CACHE_SIZE_KEY, invalid);
            EXPECT_EQ(AppSettings::CacheSizeMB(settings), 500);
        }
        settings.setValue(AppSettings::CACHE_SIZE_KEY, 0);
    }
    EXPECT_EQ(AppSettings::CacheSizeMB(QSettings(path, QSettings::IniFormat)), 0);
}

TEST_F(RoutingProviderTest, ReusesClosestGraphAndEvictsLeastRecentlyUsedFirst)
{
    const auto testMode = QStandardPaths::isTestModeEnabled();
    const auto name = QCoreApplication::applicationName();
    const auto restore = qScopeGuard([testMode, name] {
        QCoreApplication::setApplicationName(name);
        QStandardPaths::setTestModeEnabled(testMode);
    });
    QStandardPaths::setTestModeEnabled(true);
    const auto testName = "PastViewerCacheTest-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QCoreApplication::setApplicationName(testName);
    const QDir root(QStandardPaths::writableLocation(QStandardPaths::CacheLocation));
    ASSERT_EQ(root.dirName(), testName);
    const auto cleanup = qScopeGuard([&root] { QDir(root).removeRecursively(); });
    const QDir cache(root.filePath("walks-v1"));
    ASSERT_TRUE(cache.mkpath("build-abandoned"));
    ASSERT_TRUE(cache.mkpath("graph_-20.46040_-bad/2"));
    const auto addGraph = [&cache](const QString & name, std::chrono::hours age) {
        const QDir graph(cache.filePath(name));
        ASSERT_TRUE(graph.mkpath("2/000"));
        QFile tile(graph.filePath("2/000/test.gph"));
        ASSERT_TRUE(tile.open(QIODevice::WriteOnly));
        ASSERT_TRUE(tile.resize(100));
        std::filesystem::last_write_time(graph.filesystemPath(), std::filesystem::file_time_type::clock::now() - age);
    };
    addGraph("graph_-20.46040_0.00000", std::chrono::hours(24));
    addGraph("graph_-20.46100_0.00000", std::chrono::hours(1));
    addGraph("graph_44.81625_20.46040", std::chrono::hours(3));

    QPromise<void> promise;
    promise.start();
    const auto graph = RoutingData::PrepareRoutingGraph({ -20.46040, 0. }, promise.future());
    promise.finish();
    ASSERT_TRUE(graph);
    EXPECT_EQ(*graph, cache.filePath("graph_-20.46040_0.00000"));
    EXPECT_FALSE(cache.exists("build-abandoned"));
    EXPECT_TRUE(cache.exists("graph_44.81625_20.46040"));

    RoutingData::TrimCache(200);
    EXPECT_FALSE(cache.exists("graph_44.81625_20.46040"));
    EXPECT_TRUE(cache.exists("graph_-20.46100_0.00000"));
    EXPECT_TRUE(cache.exists(*graph));
    RoutingData::TrimCache(100);
    EXPECT_FALSE(cache.exists("graph_-20.46100_0.00000"));
    EXPECT_TRUE(cache.exists(*graph));
    RoutingData::TrimCache(99);
    EXPECT_FALSE(cache.exists(*graph));
    addGraph("graph_44.81625_20.46040", std::chrono::hours(1));
    QSettings settings;
    settings.setValue(AppSettings::CACHE_SIZE_KEY, 0);
    RoutingProvider::TrimCacheAsync();
    EXPECT_TRUE(QThreadPool::globalInstance()->waitForDone(5000));
    settings.remove(AppSettings::CACHE_SIZE_KEY);
    EXPECT_FALSE(cache.exists("graph_44.81625_20.46040"));
    EXPECT_TRUE(cache.exists("graph_-20.46040_-bad/2"));
}

TEST_F(RoutingProviderTest, CancelledFutureSkipsGraphAndDownload)
{
    QPromise<Result<DisplayTour>> promise;
    promise.start();
    auto request = promise.future();
    const QFuture<void> future = request;
    request.cancel();

    const auto graph = RoutingData::PrepareRoutingGraph(start, future);
    ASSERT_FALSE(graph);
    EXPECT_EQ(graph.error(), Error::Cancelled);
    const auto output = directory.filePath("area.osm.pbf");
    const auto download = RoutingData::Download(output, start, future);
    ASSERT_FALSE(download);
    EXPECT_EQ(download.error(), Error::Cancelled);
    EXPECT_FALSE(QFileInfo::exists(output));
    promise.finish();
}

TEST_F(RoutingProviderTest, CancellingActiveWatcherReportsTimeout)
{
    Generate(missing);
    auto * watcher = missing.findChild<QFutureWatcherBase *>();
    ASSERT_NE(watcher, nullptr);
    // Simulate the timeout timer. User cancellation detaches the watcher first.
    watcher->cancel();
    Wait();
    ASSERT_EQ(results.size(), 1);
    ASSERT_FALSE(results.front());
    EXPECT_EQ(results.front().error(), Error::Timeout);
}

TEST_F(RoutingProviderTest, CancelAndDestructionSuppressPendingResults)
{
    Generate(missing);
    missing.Cancel();
    {
        RoutingProvider temporary(directory.filePath("other.tar"));
        Generate(temporary);
    }
    ASSERT_TRUE(QThreadPool::globalInstance()->waitForDone(5000));
    QCoreApplication::processEvents();
    EXPECT_TRUE(results.empty());
}

TEST_F(RoutingProviderTest, ControllerCancelsQueuedWalkAndReportsMissingData)
{
    AutoTourController controller(raw, missing);
    QStringList cancellations;
    QObject::connect(&controller, &AutoTourController::generationCancelled, &loop, [&](const QString & reason, int latencyMs) {
        EXPECT_GE(latencyMs, 0);
        cancellations.append(reason);
    });
    controller.Cancel();
    controller.Generate(start);
    controller.Cancel("button");
    controller.Cancel("navigation");
    QCoreApplication::processEvents();
    EXPECT_EQ(controller.GetState(), AutoTourController::Idle);
    EXPECT_EQ(cancellations, QStringList { "button" });

    controller.Generate({});
    QCoreApplication::processEvents();
    EXPECT_EQ(controller.GetState(), AutoTourController::Failed);
    EXPECT_FALSE(controller.GetErrorMessage().isEmpty());

    QString reason;
    QObject::connect(&controller, &AutoTourController::generationFailed, &loop, [&](const QString & value) {
        reason = value;
        loop.quit();
    });
    controller.Generate(start);
    Wait();
    EXPECT_EQ(reason, "coverage");
    EXPECT_EQ(controller.GetErrorMessage(), "Walking map data is unavailable for this area. Try another starting point.");
    EXPECT_EQ(controller.GetState(), AutoTourController::Failed);
    EXPECT_FALSE(controller.GetGeneratedTour().isValid());
    controller.Cancel("navigation");
    EXPECT_EQ(cancellations, QStringList { "button" });
}

TEST_F(RoutingProviderTest, SuspensionCancelsActiveRouteCalculationOnce)
{
    AutoTourController controller(raw, missing);
    QStringList cancellations;
    QObject::connect(&controller, &AutoTourController::generationCancelled, &loop, [&](const QString & reason) {
        cancellations.append(reason);
    });
    QObject::connect(&controller, &AutoTourController::StateChanged, &loop, [&] {
        if (controller.GetState() == AutoTourController::CalculatingRoute)
            controller.Cancel("suspended");
    });
    controller.Generate(start);
    QCoreApplication::processEvents();
    controller.Cancel("navigation");
    EXPECT_EQ(cancellations, QStringList { "suspended" });
    EXPECT_EQ(controller.GetState(), AutoTourController::Idle);
}

TEST_F(RoutingProviderTest, GeneratesRoundTripFromSnapshotAndPublishesOnlyLatest)
{
    const auto archive = qEnvironmentVariable("PASTVIEWER_TEST_SERBIA_TILES");
    if (archive.isEmpty())
        GTEST_SKIP() << "Set PASTVIEWER_TEST_SERBIA_TILES to a Valhalla archive covering central Belgrade";
    RoutingProvider provider(archive);
    Generate(provider);
    Generate(provider, true);
    raw.clear();
    Wait();
    ASSERT_EQ(results.size(), 1);
    ASSERT_TRUE(results.front()) << static_cast<int>(results.front().error());
    const auto & tour = *results.front();
    EXPECT_EQ(tour.stopCount, 5);
    ASSERT_GT(tour.tourPath.size(), tour.stopCount);
    EXPECT_LT(tour.tourPath.front().distanceTo(start), 35.);
    EXPECT_LT(tour.tourPath.back().distanceTo(start), 35.);
    EXPECT_LE(tour.estimatedSeconds, AutoTourOptions { .minutes = 60 }.Budget());
}

TEST_F(RoutingProviderTest, GeneratesFiveStopsThroughPastVuParserWithoutChangingSelection)
{
    const auto archive = qEnvironmentVariable("PASTVIEWER_TEST_SERBIA_TILES");
    if (archive.isEmpty())
        GTEST_SKIP() << "Set PASTVIEWER_TEST_SERBIA_TILES to a Valhalla archive covering central Belgrade";
    RoutingProvider provider(archive);
    BaseModel model(nullptr);
    auto * reply = new Reply(&model);
    reply->Complete(R"({"result":{"photos":[
        {"cid":1,"geo":[44.81707,20.45953],"title":"A","file":"1.jpg","year":1900,"dir":"ne"},
        {"cid":2,"geo":[44.81802,20.45712],"title":"B","file":"2.jpg","year":1910,"dir":"ne"},
        {"cid":3,"geo":[44.81952,20.45654],"title":"C","file":"3.jpg","year":1920,"dir":"ne"},
        {"cid":4,"geo":[44.82022,20.45815],"title":"D","file":"4.jpg","year":1930,"dir":"ne"},
        {"cid":5,"geo":[44.81863,20.46097],"title":"E","file":"5.jpg","year":1940,"dir":"ne"}
    ]}})");
    ASSERT_TRUE(QMetaObject::invokeMethod(&model, "OnNetworkReplyFinished", Qt::DirectConnection, Q_ARG(QNetworkReply *, reply)));
    ASSERT_EQ(model.rowCount(), 5);
    model.setData(model.index(2), true, BaseModel::Selected);
    provider.Generate({ .start = start, .minutes = 60 },
        model,
        [this](auto result) { results.append(result); loop.quit(); });
    Wait();
    ASSERT_EQ(results.size(), 1);
    ASSERT_TRUE(results.first()) << static_cast<int>(results.first().error());
    const auto & tour = *results.first();
    EXPECT_EQ(tour.stopCount, 5);
    for (const auto & stop : tour.stops)
    {
        ASSERT_FALSE(stop.photos.empty());
        const auto & photo = stop.photos.first();
        EXPECT_EQ(photo.thumbnailUrl, QString("https://img.pastvu.com/h/%1.jpg").arg(photo.cid));
        EXPECT_EQ(photo.bearing, 45);
    }
    EXPECT_TRUE(model.index(2).data(BaseModel::Selected).toBool());
}

TEST_F(RoutingProviderTest, CancelDuringMapDownload)
{
    if (!qEnvironmentVariableIsSet("PASTVIEWER_TEST_DOWNLOAD"))
        GTEST_SKIP() << "Set PASTVIEWER_TEST_DOWNLOAD to test OpenPlanetData";
    QPromise<void> promise;
    promise.start();
    auto future = promise.future();
    const auto output = directory.filePath("area.osm.pbf");
    // Cancel from the event loop that waits for the first HTTP response.
    QTimer::singleShot(0, [future]() mutable { future.cancel(); });
    const auto download = RoutingData::Download(output, start, future);
    ASSERT_FALSE(download);
    EXPECT_EQ(download.error(), Error::Cancelled);
    EXPECT_TRUE(future.isCanceled());
    EXPECT_FALSE(QFileInfo::exists(output));
    promise.finish();
}

TEST_F(RoutingProviderTest, OnDemandBelgradeWalk)
{
    if (!qEnvironmentVariableIsSet("PASTVIEWER_TEST_DOWNLOAD"))
        GTEST_SKIP() << "Set PASTVIEWER_TEST_DOWNLOAD to test OpenPlanetData";
    const auto testMode = QStandardPaths::isTestModeEnabled();
    const auto name = QCoreApplication::applicationName();
    const auto restore = qScopeGuard([testMode, name] {
        QCoreApplication::setApplicationName(name);
        QStandardPaths::setTestModeEnabled(testMode);
    });
    QCoreApplication::setApplicationName("PastViewerRoutingTests");
    QStandardPaths::setTestModeEnabled(true);
    RoutingProvider provider;
    Generate(provider);
    QTimer::singleShot(std::chrono::minutes(4), &loop, &QEventLoop::quit);
    loop.exec();
    ASSERT_EQ(results.size(), 1);
    ASSERT_TRUE(results.front()) << static_cast<int>(results.front().error());
    EXPECT_EQ(results.front()->stopCount, 5);
    ASSERT_GT(results.front()->tourPath.size(), 5);

    // Repeat with the actual UI budget and verify the controller publishes the walk.
    AutoTourController controller(raw, provider);
    QObject::connect(&controller, &AutoTourController::generationCancelled, &loop, [] {
        ADD_FAILURE() << "Clearing a ready walk should not count as a cancellation";
    });
    QObject::connect(&controller, &AutoTourController::generated, &loop, &QEventLoop::quit);
    QObject::connect(&controller, &AutoTourController::generationFailed, &loop, &QEventLoop::quit);
    controller.Generate(start);
    Wait();
    ASSERT_EQ(controller.GetState(), AutoTourController::Ready);
    const auto walk = controller.GetGeneratedTour().value<DisplayTour>();
    EXPECT_GE(walk.stopCount, MINIMUM_STOPS);
    EXPECT_LE(walk.estimatedSeconds, AutoTourOptions {}.Budget());
    controller.Cancel();
    EXPECT_FALSE(controller.GetGeneratedTour().isValid());
}
}
