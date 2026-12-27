#include <bit>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <stdexcept>

#include <QDir>
#include <QEventLoop>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTemporaryDir>
#include <QTimer>
#include <QtEndian>

#include <clarisma/util/Crc32C.h>

#include <geodesk/feature/FeatureStore_Transaction.h>
#include <geodesk/geodesk.h>
#include <geodesk/query/TileIndexWalker.h>

#include <osmium/builder/osm_object_builder.hpp>
#include <osmium/io/pbf_output.hpp>

#include <glog/logging.h>

#include "GolHeaderView.h"
#include "RoutingData.h"
#include "Failure.h"

namespace RoutingData {
namespace {
using Feature = geodesk::Feature;
using Objects = std::map<int64_t, Feature>;
using namespace osmium::builder;

void WriteTags(Builder & parent, const Feature & feature)
{
    if (feature.isAnonymousNode())
        return;
    TagListBuilder list { parent };
    for (auto tag : feature.tags())
        list.add_tag(std::string(tag.key()), std::string(tag.value()));
}

Result<void> ExportArea(const char * input, const char * output, const geodesk::Box & box, const QFuture<void> & future)
{
    geodesk::Features world(input);
    Objects nodes, ways, relations;
    for (auto f : world(box))
    {
        auto & objects = f.isNode() ? nodes
                       : f.isWay()  ? ways
                                    : relations;
        objects.emplace(f.id(), f);
    }
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    // Retain the complete rings of multipolygons intersecting the box.
    for (const auto & [id, relation] : relations)
    {
        if (relation["type"] != "multipolygon")
            continue;
        for (auto member : relation.members())
            if (member.isWay())
                ways.emplace(member.id(), member);
    }
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    if (ways.empty())
        return std::unexpected(Error::MissingRoutingData);
    // Include the full node chain even where a way crosses the requested boundary.
    for (const auto & [id, way] : ways)
    {
        for (Feature n : way.nodes())
        {
            if (n.id() <= 0)
                throw std::runtime_error("Missing way-node IDs in GOL");
            nodes.emplace(n.id(), n);
        }
    }
    osmium::io::File out(output, "pbf,add_metadata=false");
    constexpr auto BUFFER_BYTES = 1024ull * 1024;
    osmium::io::Writer writer(out);
    osmium::memory::Buffer buffer(BUFFER_BYTES, osmium::memory::Buffer::auto_grow::yes);
    auto commit = [&] {
        buffer.commit();
        if (buffer.committed() >= BUFFER_BYTES / 2)
        {
            if (future.isCanceled())
                return false;
            writer(std::move(buffer));
            buffer = osmium::memory::Buffer(BUFFER_BYTES, osmium::memory::Buffer::auto_grow::yes);
        }
        return true;
    };
    for (const auto & [id, n] : nodes)
    {
        {
            NodeBuilder b(buffer);
            b.set_id(id);
            b.set_location(osmium::Location(n.lon(), n.lat()));
            WriteTags(b, n);
        }
        if (!commit())
            return std::unexpected(Error::Cancelled);
    }
    for (const auto & [id, w] : ways)
    {
        {
            WayBuilder b(buffer);
            b.set_id(id);
            WriteTags(b, w);
            WayNodeListBuilder refs(b);
            for (auto n : w.nodes())
                refs.add_node_ref(n.id());
        }
        if (!commit())
            return std::unexpected(Error::Cancelled);
    }
    for (const auto & [id, r] : relations)
    {
        {
            RelationBuilder b(buffer);
            b.set_id(id);
            WriteTags(b, r);
            RelationMemberListBuilder members(b);
            for (auto m : r.members())
            {
                auto type = m.isNode() ? osmium::item_type::node
                          : m.isWay()  ? osmium::item_type::way
                                       : osmium::item_type::relation;
                members.add_member(type, m.id(), std::string(m.role()));
            }
        }
        if (!commit())
            return std::unexpected(Error::Cancelled);
    }
    if (buffer.committed())
        writer(std::move(buffer));
    writer.close();
    return {};
}

constexpr auto WORD_SIZE = sizeof(uint32_t);
constexpr auto PAGE = 4096ll;
constexpr auto HTTP_PARTIAL_CONTENT = 206;
constexpr auto TRANSFER_TIMEOUT = std::chrono::seconds { 30 };
constexpr auto CANCELLATION_POLL_INTERVAL = std::chrono::milliseconds { 200 };
constexpr auto MAX_TRANSFER = 96ll * 1024 * 1024;
constexpr auto MAX_RANGE = 32ll * 1024 * 1024;
constexpr auto HALF_WIDTH_METRES = 2500.;
constexpr auto ARCHIVE = "https://download.openplanetdata.com/osm/planet/gol/v2/planet-latest.osm.gol";

void ValidateOrThrow(bool condition, const char * message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct Archive
{
    const QFuture<void> & future;
    QNetworkAccessManager network { nullptr };
    QByteArray version;
    qint64 remaining { MAX_TRANSFER };

    Result<QByteArray> DownloadRange(const qint64 offset, const qint64 size)
    {
        if (future.isCanceled())
            return std::unexpected(Error::Cancelled);
        ValidateOrThrow(offset >= 0 && size > 0, "Invalid OpenPlanetData byte range");
        if (size > MAX_RANGE || size > remaining)
        {
            LOG(WARNING) << "OpenPlanetData download limit exceeded";
            return std::unexpected(Error::DownloadFailed);
        }
        remaining -= size;

        const auto range = QByteArray::number(offset) + "-" + QByteArray::number(offset + size - 1);
        std::unique_ptr<QNetworkReply> reply(network.get(CreateRequest(range)));
        WaitForResponse(*reply, size);
        if (future.isCanceled())
            return std::unexpected(Error::Cancelled);

        const auto etag = ValidateResponse(*reply, range, size);
        if (!etag)
            return std::unexpected(etag.error());
        if (version.isEmpty())
            version = *etag;
        return reply->readAll();
    }

private:
    QNetworkRequest CreateRequest(const QByteArray & range) const
    {
        QNetworkRequest request { QUrl(ARCHIVE) };
        request.setRawHeader("Range", "bytes=" + range);
        request.setRawHeader("Accept-Encoding", "identity");
        if (!version.isEmpty())
            request.setRawHeader("If-Match", version);
        request.setTransferTimeout(TRANSFER_TIMEOUT);
        return request;
    }

    void WaitForResponse(QNetworkReply & reply, const qint64 expectedSize) const
    {
        // Allow one extra byte so an oversized response can be detected before reading it all.
        reply.setReadBufferSize(expectedSize + 1);
        QEventLoop loop;
        QObject::connect(&reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
        QObject::connect(&reply, &QNetworkReply::readyRead, &loop, [&] {
            if (false
                || reply.bytesAvailable() > expectedSize
                || reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != HTTP_PARTIAL_CONTENT)
                reply.abort();
        });
        QTimer timer;
        QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
            if (future.isCanceled())
                reply.abort();
        });
        timer.start(CANCELLATION_POLL_INTERVAL);
        if (!reply.isFinished())
            loop.exec();
    }

    Result<QByteArray> ValidateResponse(const QNetworkReply & reply, const QByteArray & range, const qint64 expectedSize) const
    {
        const auto status = reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto error = reply.error();
        if (error != QNetworkReply::NoError || status != HTTP_PARTIAL_CONTENT)
        {
            LOG(WARNING) << "OpenPlanetData request failed: HTTP " << status
                         << ", Qt network error " << static_cast<int>(error) << " (" << reply.errorString().toStdString() << ")";
            return std::unexpected(DownloadError(error));
        }

        const auto etag = reply.rawHeader("ETag");
        const auto contentRange = reply.rawHeader("Content-Range");
        const auto receivedBytes = reply.bytesAvailable();
        const auto matchingVersion = !etag.isEmpty() && (version.isEmpty() || etag == version);
        if (!contentRange.startsWith("bytes " + range + "/") || !matchingVersion || receivedBytes != expectedSize)
        {
            LOG(WARNING) << "Invalid OpenPlanetData range response: " << contentRange.toStdString()
                         << ", expected " << range.toStdString() << ", received bytes " << receivedBytes
                         << ", matching ETag " << (matchingVersion ? "true" : "false");
            return std::unexpected(Error::DownloadFailed);
        }
        return etag;
    }
};

// GOL v2 uses relative child pointers. Validate them before handing the
// downloaded bytes to TileIndexWalker, which does not take a buffer length.
void ValidateBranch(std::span<const uint32_t> slots, size_t tip, geodesk::ZoomLevels levels, int zoom, size_t & remaining)
{
    const auto step = levels.skippedAfterLevel(zoom) + 1;
    ValidateOrThrow(step > 0 && step <= 3 && tip + 2 < slots.size(), "Invalid GOL tile index branch");
    const auto maskBits = 1u << (static_cast<unsigned>(step) * 2u);
    const auto mask = qFromLittleEndian<uint64_t>(&slots[tip + 1]);
    const auto count = static_cast<size_t>(std::popcount(mask & (UINT64_MAX >> (64u - maskBits))));
    const auto first = tip + (maskBits == 64 ? 3 : 2);
    ValidateOrThrow(first + count <= slots.size() && count <= remaining, "GOL child entries exceed tile index bounds");
    remaining -= count;
    for (auto i = first; i < first + count; ++i)
    {
        const geodesk::TileIndexEntry entry(slots[i]);
        if (entry.status() == geodesk::TileIndexEntry::CHILD_TILE_PTR)
        {
            // Clear the status bits before converting the signed byte offset to slots.
            const auto offset = static_cast<int32_t>(slots[i] & ~3u);
            const auto next = static_cast<int64_t>(i) + offset / 4;
            ValidateOrThrow(next > 0 && next < std::ssize(slots), "GOL child pointer outside tile index");
            ValidateBranch(slots, static_cast<size_t>(next), levels, zoom + step, remaining);
        }
    }
}

geodesk::FeatureStore::Settings ReadSettings(const GolHeaderView & header)
{
    using namespace geodesk;
    const auto tipCount = header.TipCount();
    ValidateOrThrow((header.Flags() & FeatureStore::Header::WAYNODE_IDS) != 0, "GOL archive lacks way-node IDs");
    ValidateOrThrow(tipCount > 0, "Empty GOL tile index");
    const FeatureStore::Settings settings {
        .zoomLevels = header.ZoomLevels(),
        .reserved = header.Reserved(),
        .rtreeBranchSize = header.RTreeBranchSize(),
        .rtreeAlgo = header.RTreeAlgorithm(),
        .maxKeyIndexes = header.MaxKeyIndexes(),
        .keyIndexMinFeatures = header.KeyIndexMinFeatures()
    };
    const ZoomLevels levels(settings.zoomLevels);
    // GeoDesk requires zoom level 0 and allows at most two consecutive skipped levels.
    levels.check();
    ValidateOrThrow(levels.count() > 1 && settings.zoomLevels < (1u << 13u), "Unsupported GOL zoom levels");
    return settings;
}

// The returned metadata borrows both the settings and the archive bytes.
geodesk::FeatureStore::Metadata MakeMetadata(const GolHeaderView & header,
    const geodesk::FeatureStore::Settings & settings,
    QByteArrayView metadataBytes)
{
    using clarisma::Crc32C;
    using geodesk::FeatureStore;
    const auto stringTableOffset = header.StringTableOffset();
    const auto propertiesOffset = header.PropertiesOffset();
    const auto * base = reinterpret_cast<const uint8_t *>(metadataBytes.constData());
    ValidateOrThrow(header.IndexSchemaOffset() == PAGE && stringTableOffset > header.IndexSchemaOffset()
                        && propertiesOffset > stringTableOffset && propertiesOffset <= PAGE + header.MetaSectionSize(),
        "Invalid GOL metadataBytes offsets");
    ValidateOrThrow(Crc32C::compute(base, metadataBytes.size()) == header.MetadataChecksum(), "GOL metadata checksum mismatch");

    const auto schemaSize = static_cast<std::size_t>(stringTableOffset - PAGE);
    ValidateOrThrow(schemaSize >= WORD_SIZE && schemaSize % WORD_SIZE == 0
                        && qFromLittleEndian<uint32_t>(base) == schemaSize / WORD_SIZE - 1,
        "Invalid GOL index schema size");

    const clarisma::UUID guid(reinterpret_cast<const uint8_t *>(header.Guid().data()));
    FeatureStore::Metadata metadata(guid);
    metadata.settings = &settings;
    metadata.flags = static_cast<int>(header.Flags());
    metadata.revision = header.Revision();
    metadata.revisionTimestamp = clarisma::DateTime(header.RevisionTimestamp());
    metadata.stringTable = base + (stringTableOffset - PAGE);
    metadata.stringTableSize = propertiesOffset - stringTableOffset;
    metadata.properties = base + (propertiesOffset - PAGE);
    metadata.propertiesSize = PAGE + header.MetaSectionSize() - propertiesOffset;
    metadata.indexedKeys = reinterpret_cast<const uint32_t *>(base);
    metadata.tipCount = header.TipCount();
    return metadata;
}

Result<std::unique_ptr<uint32_t[]>> ReadTileIndex(Archive & archive, const GolHeaderView & header)
{
    const auto tipCount = static_cast<std::size_t>(header.TipCount());
    const auto indexSize = (static_cast<qint64>(tipCount) + 1) * static_cast<qint64>(WORD_SIZE);
    const auto bytes = archive.DownloadRange(PAGE * header.TileIndex(), indexSize);
    if (!bytes)
        return std::unexpected(bytes.error());
    // The walker reads a full 64-bit child mask even for a final 32-bit mask.
    auto index = std::make_unique<uint32_t[]>(tipCount + 2);
    std::memcpy(index.get(), bytes->constData(), bytes->size());
    // The first word stores the index size in bytes, excluding itself.
    ValidateOrThrow(index[0] == tipCount * WORD_SIZE, "GOL tile index size mismatch");
    auto remaining = tipCount;
    ValidateBranch({ index.get(), tipCount + 1 }, 1, geodesk::ZoomLevels(header.ZoomLevels()), 0, remaining);
    return index;
}

struct TileSelection
{
    std::map<uint32_t, uint32_t> tipByPage;
    std::set<uint32_t> pages;
};

TileSelection PrepareLocalIndex(std::span<uint32_t> index, const GolHeaderView & header, const geodesk::Box & box)
{
    using namespace geodesk;
    using clarisma::Crc32C;
    const auto tipCount = header.TipCount();
    TileSelection tiles;
    // The remote index points into the planet archive. Keep its tree but clear
    // all data pages before committing the selected tiles to the local store.
    const clarisma::DataPtr data(reinterpret_cast<uint8_t *>(index.data()));
    TileIndexWalker local(data, header.ZoomLevels(), box, nullptr);
    do
    {
        const uint32_t tip = local.currentTip();
        ValidateOrThrow(tip <= tipCount, "Local tile pointer outside GOL tile index");
        const TileIndexEntry entry(index[tip]);
        if (entry.status() == TileIndexEntry::CURRENT)
            tiles.tipByPage.emplace(entry.page(), tip);
    }
    while (local.next());
    // The next page bounds each download, even when that tile lies outside the box.
    tiles.pages.insert(header.TileIndex());
    TileIndexWalker world(data, header.ZoomLevels(), Box::ofWorld(), nullptr);
    do
    {
        const uint32_t tip = world.currentTip();
        ValidateOrThrow(tip <= tipCount, "World tile pointer outside GOL tile index");
        tiles.pages.insert(TileIndexEntry(index[tip]).page());
        index[tip] = 0;
    }
    while (world.next());
    ValidateOrThrow(Crc32C::compute(index.data(), index.size_bytes()) == header.TileIndexChecksum(),
        "GOL tile index checksum mismatch");
    return tiles;
}

Result<void> CopyTiles(Archive & source, const TileSelection & tiles, geodesk::FeatureStore::Transaction & destination)
{
    using clarisma::Crc32C;
    for (const auto & [page, tip] : tiles.tipByPage)
    {
        const auto next = tiles.pages.upper_bound(page);
        ValidateOrThrow(next != tiles.pages.end(), "Missing next GOL tile page");
        const auto tile = source.DownloadRange(PAGE * page, PAGE * (*next - page));
        if (!tile)
            return std::unexpected(tile.error());
        const auto * ptr = reinterpret_cast<const uint8_t *>(tile->constData());
        const int64_t length = qFromLittleEndian<uint32_t>(ptr);
        ValidateOrThrow(length >= 4 && length + 4 <= tile->size(), "Invalid GOL tile length");
        ValidateOrThrow(Crc32C::compute(ptr, length) == qFromLittleEndian<uint32_t>(ptr + length),
            "GOL tile checksum mismatch");
        destination.putTile(geodesk::Tip(tip), { ptr, static_cast<size_t>(length + 4) });
    }
    return {};
}

Result<void> ExtractGeoDeskArea(Archive & archive, const QString & path, const geodesk::Box & box)
{
    using geodesk::FeatureStore;
    const auto first = archive.DownloadRange(0, PAGE);
    if (!first)
        return std::unexpected(first.error());
    const GolHeaderView header(*first);
    const auto settings = ReadSettings(header);
    const auto metadata = archive.DownloadRange(PAGE, header.MetaSectionSize());
    if (!metadata)
        return std::unexpected(metadata.error());
    const auto storeMetadata = MakeMetadata(header, settings, *metadata);
    auto index = ReadTileIndex(archive, header);
    if (!index)
        return std::unexpected(index.error());
    const auto tiles = PrepareLocalIndex({ index->get(), header.TipCount() + 1 }, header, box);

    if (tiles.tipByPage.empty())
        return std::unexpected(Error::MissingRoutingData);

    FeatureStore store;
    store.open(path.toStdString().c_str(), FeatureStore::OpenMode::CREATE);
    {
        FeatureStore::Transaction transaction(store);
        transaction.begin();
        transaction.setup(storeMetadata, std::move(*index));
        if (auto result = CopyTiles(archive, tiles, transaction); !result)
            return result;
        transaction.commit();
    }
    store.close();
    return {};
}
}

Result<void> Download(const QString & output, const QGeoCoordinate & start, const QFuture<void> & future)
try
{
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    const auto west = start.atDistanceAndAzimuth(HALF_WIDTH_METRES, 270);
    const auto north = start.atDistanceAndAzimuth(HALF_WIDTH_METRES, 0);
    const auto east = start.atDistanceAndAzimuth(HALF_WIDTH_METRES, 90);
    const auto south = start.atDistanceAndAzimuth(HALF_WIDTH_METRES, 180);
    const auto box = geodesk::Box::ofWSEN(west.longitude(), south.latitude(), east.longitude(), north.latitude());
    QTemporaryDir temp;
    if (!temp.isValid())
    {
        LOG(WARNING) << "Cannot create temporary directory for GOL data: " << temp.errorString().toStdString();
        return std::unexpected(StorageError(QDir::tempPath()));
    }
    const auto path = temp.filePath("area.gol");
    Archive archive { future };
    if (auto result = ExtractGeoDeskArea(archive, path, box); !result)
        return result;
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    return ExportArea(path.toStdString().c_str(), output.toStdString().c_str(), box, future);
}
catch (const std::exception & e)
{
    if (future.isCanceled())
        return std::unexpected(Error::Cancelled);
    LOG(WARNING) << "Walking map extraction failed: " << e.what();
    return std::unexpected(ProcessingError(e, Error::InvalidRoutingData));
}
}
