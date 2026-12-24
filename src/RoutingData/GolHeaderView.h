#pragma once

#include <QByteArrayView>
#include <QtEndian>

#include <cstddef>
#include <cstdint>
#include <span>

namespace RoutingData {

// The backing page must remain alive and unchanged while the view is used.
// Byte offsets refer to the GOL v2 file format, independent of C++ object layout.
class GolHeaderView final
{
public:
    explicit GolHeaderView(QByteArrayView page);
    // Prevent dangling views constructed from temporary byte arrays.
    GolHeaderView(const QByteArray &&) = delete;

    uint32_t Magic() const
    {
        return Read<uint32_t, 0>(m_data);
    }

    uint16_t VersionHigh() const
    {
        return Read<uint16_t, 4>(m_data);
    }

    uint16_t VersionLow() const
    {
        return Read<uint16_t, 6>(m_data);
    }

    uint32_t MetaSectionSize() const
    {
        return Read<uint32_t, 20>(m_data);
    }

    QByteArrayView Guid() const
    {
        return QByteArrayView(m_data.subspan<GUID_OFFSET, GUID_SIZE>().data(), GUID_SIZE);
    }

    uint32_t Flags() const
    {
        return Read<uint32_t, 80>(m_data);
    }

    int32_t StringTableOffset() const
    {
        return Read<int32_t, 84>(m_data);
    }

    int32_t IndexSchemaOffset() const
    {
        return Read<int32_t, 88>(m_data);
    }

    int32_t PropertiesOffset() const
    {
        return Read<int32_t, 92>(m_data);
    }

    uint16_t ZoomLevels() const
    {
        return Read<uint16_t, 96>(m_data);
    }

    uint16_t Reserved() const
    {
        return Read<uint16_t, 98>(m_data);
    }

    uint16_t RTreeBranchSize() const
    {
        return Read<uint16_t, 100>(m_data);
    }

    uint8_t RTreeAlgorithm() const
    {
        return Read<uint8_t, 102>(m_data);
    }

    uint8_t MaxKeyIndexes() const
    {
        return Read<uint8_t, 103>(m_data);
    }

    uint32_t KeyIndexMinFeatures() const
    {
        return Read<uint32_t, 104>(m_data);
    }

    uint32_t TipCount() const
    {
        return Read<uint32_t, 108>(m_data);
    }

    uint32_t MetadataChecksum() const
    {
        return Read<uint32_t, 112>(m_data);
    }

    uint32_t TileIndexChecksum() const
    {
        return Read<uint32_t, 116>(m_data);
    }

    uint32_t Revision() const
    {
        return Read<uint32_t, 0>(m_snapshot);
    }

    int64_t RevisionTimestamp() const
    {
        return Read<int64_t, 8>(m_snapshot);
    }

    uint32_t TileIndex() const
    {
        return Read<uint32_t, 24>(m_snapshot);
    }

private:
    static constexpr auto HEADER_SIZE = 512;
    static constexpr auto CHECKSUM_OFFSET = 504;
    static constexpr auto GUID_OFFSET = 64;
    static constexpr auto GUID_SIZE = 16;
    static constexpr auto SNAPSHOTS_OFFSET = 128;
    static constexpr auto SNAPSHOT_SIZE = 64;
    static constexpr auto SNAPSHOT_COUNT = 2;

    using HeaderSpan = std::span<const char, HEADER_SIZE>;
    using SnapshotSpan = std::span<const char, SNAPSHOT_SIZE>;

    static HeaderSpan CheckedHeader(QByteArrayView page);
    SnapshotSpan CheckedSnapshot() const;

    template <typename T, std::size_t Offset, std::size_t Size>
    static T Read(std::span<const char, Size> data)
    {
        static_assert(Size != std::dynamic_extent && Offset <= Size && sizeof(T) <= Size - Offset);
        return qFromLittleEndian<T>(data.data() + Offset);
    }

    HeaderSpan m_data;
    SnapshotSpan m_snapshot;
};

}
