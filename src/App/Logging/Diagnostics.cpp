#include "Diagnostics.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSet>
#include <QTemporaryFile>
#include <QtCore/private/qzipwriter_p.h>

namespace PastViewer::Logging {
namespace {

QFileInfoList LogFiles(const QDir & logs)
{
    static const QRegularExpression pattern(R"(\.log\.(INFO|WARNING|ERROR|FATAL)\.\d{8}-\d{6}\.\d+$)");
    auto files = logs.entryInfoList(QDir::Files | QDir::NoSymLinks | QDir::Hidden, QDir::Time);
    files.removeIf([](const QFileInfo & file) { return !pattern.match(file.fileName()).hasMatch(); });
    return files;
}

QByteArray Filter(const QByteArray & data)
{
    // Skip glog's machine header and unstructured continuations. Omit whole
    // messages containing paths, URLs, credentials or likely location data.
    static const QRegularExpression record(R"(^[IWEF]\d{4,8} \d\d:\d\d:\d\d[^\n]*?\] )");
    static const QRegularExpression sensitive(
        R"(([/\\]|@|authorization|bearer|token|cookie|secret|password|api[_-]?key|receipt|latitude|longitude|coordinate|\b(lat|lon|lng|gps)\b|\b\d{1,3}\.\d{4,}\b))",
        QRegularExpression::CaseInsensitiveOption);
    QByteArray result;
    for (auto line : QString::fromUtf8(data).tokenize(u'\n'))
    {
        if (line.size() > 32768)
            continue;
        const auto prefix = record.matchView(line);
        if (prefix.hasMatch() && !sensitive.matchView(line.sliced(prefix.capturedEnd())).hasMatch())
            result += line.toUtf8() + '\n';
    }
    return result;
}

} // namespace

void PruneLogs(const QDir & logs)
{
    const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-7);
    const auto suffix = "." + QString::number(QCoreApplication::applicationPid());
    QSet<QString> active;
    QFileInfoList closed;
    auto remaining = qint64 { MaxBytes };
    for (const auto & file : LogFiles(logs))
    {
        // Reserve space for the newest file per severity for this process
        // before applying the budget to older, closed files.
        const auto severity = file.fileName().section('.', -3, -3);
        if (file.fileName().endsWith(suffix) && !active.contains(severity))
        {
            active.insert(severity);
            remaining -= file.size();
        }
        else
            closed.append(file);
    }
    for (const auto & file : closed)
        if (file.lastModified() < cutoff || file.size() > remaining)
            QFile::remove(file.absoluteFilePath());
        else
            remaining -= file.size();
}

void PruneReports(const QDir & reports)
{
    const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-1);
    for (const auto & file : reports.entryInfoList({ "PastViewer-diagnostics-*.zip" }, QDir::Files | QDir::NoSymLinks))
        if (file.lastModified() < cutoff)
            QFile::remove(file.absoluteFilePath());
}

QString CreateReport(const QDir & logs, const QDir & reports, const QJsonObject & device)
{
    const auto now = QDateTime::currentDateTimeUtc();
    const auto metadata = QJsonDocument(device).toJson();
    // INFO already includes higher severities. Read newest sessions first,
    // reserving space for ZIP headers and compression overhead.
    auto remaining = qint64 { MaxBytes - metadata.size() - 65536 };
    QByteArray contents;
    for (const auto & file : LogFiles(logs))
    {
        if (remaining <= 0 || file.lastModified() < now.addDays(-7))
            break;
        if (!file.fileName().contains(".log.INFO."))
            continue;
        QFile input(file.absoluteFilePath());
        if (!input.open(QIODevice::ReadOnly) || !input.seek(qMax<qint64>(0, file.size() - remaining)))
            continue;
        const auto data = input.read(remaining);
        remaining -= data.size();
        contents.prepend(Filter(data));
    }
    if (contents.isEmpty() || !reports.mkpath("."))
        return {};

    QTemporaryFile output(reports.filePath("PastViewer-diagnostics-" + now.toString("yyyyMMdd-HHmmss") + "-XXXXXX.zip"));
    if (!output.open())
        return {};
    QZipWriter zip(&output);
    zip.addFile("device.json", metadata);
    zip.addFile("pastviewer.log", contents);
    zip.close();
    if (zip.status() != QZipWriter::NoError || output.error() != QFileDevice::NoError || output.size() > MaxBytes)
        return {};
    output.setAutoRemove(false);
    return output.fileName();
}

} // namespace PastViewer::Logging
