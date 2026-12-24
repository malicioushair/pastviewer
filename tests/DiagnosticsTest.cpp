#include "App/Logging/Diagnostics.h"
#include "App/Utils/AppSettings.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtCore/private/qzipreader_p.h>
#include <gtest/gtest.h>

namespace {
using namespace PastViewer::Logging;

constexpr auto First = "app.host.user.log.INFO.20260101-101010.0";
constexpr auto Second = "app.host.user.log.INFO.20260102-101010.0";
constexpr auto Prefix = "I20260102 10:10:10.000000 0x1 Test.cpp:42] ";

class Diagnostics : public testing::Test
{
protected:
    QTemporaryDir temp;
    QDir logs {temp.path()};
    QDir reports {logs.filePath("reports")};

    void Write(const QString & name, const QByteArray & data, int daysAgo = 0)
    {
        QFile file(logs.filePath(name));
        ASSERT_TRUE(file.open(QIODevice::WriteOnly));
        ASSERT_EQ(file.write(data), data.size());
        ASSERT_TRUE(file.flush());
        ASSERT_TRUE(file.setFileTime(QDateTime::currentDateTimeUtc().addDays(-daysAgo), QFileDevice::FileModificationTime));
    }
};

TEST_F(Diagnostics, ReadsCurrentPreferencesAcrossSettingsInstances)
{
    const auto path = logs.filePath("preferences.ini");
    QSettings writer(path, QSettings::IniFormat);
    const QSettings reader(path, QSettings::IniFormat);
    const auto systemLanguage = AppSettings::Language(reader);
    EXPECT_TRUE(AppSettings::ProximityNotificationsEnabled(reader));
    EXPECT_EQ(AppSettings::CacheSizeMB(reader), 500);

    AppSettings::SetLanguage(writer, "sr");
    AppSettings::SetProximityNotificationsEnabled(writer, false);
    writer.setValue(AppSettings::CACHE_SIZE_KEY, 100);
    EXPECT_EQ(AppSettings::Language(reader), "sr");
    EXPECT_FALSE(AppSettings::ProximityNotificationsEnabled(reader));
    EXPECT_EQ(AppSettings::CacheSizeMB(reader), 100);

    writer.clear();
    EXPECT_EQ(AppSettings::Language(reader), systemLanguage);
    EXPECT_TRUE(AppSettings::ProximityNotificationsEnabled(reader));
}

TEST_F(Diagnostics, ExportsRecentSessionsInOrderWithoutSensitiveRecordsOrDuplicates)
{
    Write(First, QByteArray("Running on machine: private-host\n") + Prefix + "first\n", 2);
    Write(Second, QByteArray(Prefix) + "second\n" + Prefix + "token=private\n" + Prefix
        + "https://example.org/secret\n" + Prefix + "44.82011, 20.40012\n" + Prefix
        + "/Users/private/file\n" + "private continuation\n");
    Write("app.host.user.log.WARNING.20260102-101010.0", QByteArray(Prefix) + "duplicate\n");
    Write("app.host.user.log.INFO.20251202-101010.0", QByteArray(Prefix) + "expired\n", 8);
    Write("other.txt", QByteArray(Prefix) + "unrelated\n");
    const QJsonObject device {{"version", "1.0"}};
    const auto path = CreateReport(logs, reports, device);
    ASSERT_TRUE(path.endsWith(".zip"));
    QZipReader zip(path);
    EXPECT_EQ(zip.count(), 2);
    EXPECT_EQ(QJsonDocument::fromJson(zip.fileData("device.json")).object(), device);
    EXPECT_EQ(zip.fileData("pastviewer.log"), QByteArray(Prefix) + "first\n" + Prefix + "second\n");
}

TEST_F(Diagnostics, CapsLargeReportAndKeepsNewestMessages)
{
    Write(First, (QByteArray(Prefix) + "older\n").repeated(120000) + Prefix + "newest\n");
    const auto path = CreateReport(logs, reports, {});
    ASSERT_FALSE(path.isEmpty());
    EXPECT_LE(QFileInfo(path).size(), MaxBytes);
    const auto data = QZipReader(path).fileData("pastviewer.log");
    EXPECT_LE(data.size(), MaxBytes);
    EXPECT_TRUE(data.endsWith("newest\n"));
}

TEST_F(Diagnostics, RejectsEmptyAndSymlinkOnlyReports)
{
    EXPECT_TRUE(CreateReport(logs, reports, {}).isEmpty());
    Write("private", QByteArray(Prefix) + "unrelated\n");
    ASSERT_TRUE(QFile::link(logs.filePath("private"), logs.filePath(First)));
    EXPECT_TRUE(CreateReport(logs, reports, {}).isEmpty());
}

TEST_F(Diagnostics, PrunesOldAndOversizedLogsAndExpiredReportsOnly)
{
    Write(First, "expired", 8);
    Write(Second, QByteArray(MaxBytes, 'a'), 1);
    const auto current = "app.host.user.log.INFO.20260103-101010." + QString::number(QCoreApplication::applicationPid());
    Write(current, "active", 2);
    Write("other.txt", "unrelated", 9);
    PruneLogs(logs);
    EXPECT_FALSE(logs.exists(First));
    EXPECT_FALSE(logs.exists(Second));
    EXPECT_TRUE(logs.exists(current));
    EXPECT_TRUE(logs.exists("other.txt"));
    Write("PastViewer-diagnostics-old.zip", "old", 2);
    Write("PastViewer-diagnostics-new.zip", "new");
    Write("other.zip", "other", 2);
    PruneReports(logs);
    EXPECT_FALSE(logs.exists("PastViewer-diagnostics-old.zip"));
    EXPECT_TRUE(logs.exists("PastViewer-diagnostics-new.zip"));
    EXPECT_TRUE(logs.exists("other.zip"));
}
} // namespace
