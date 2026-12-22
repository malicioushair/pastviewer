#pragma once

#include <QByteArrayView>
#include <QtEndian>

#include <cstdint>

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
        return Read<uint32_t, 0>();
    }

    uint16_t VersionHigh() const
    {
        return Read<uint16_t, 4>();
    }

    uint16_t VersionLow() const
    {
        return Read<uint16_t, 6>();
    }

    uint32_t MetaSectionSize() const
    {
        return Read<uint32_t, 20>();
    }

    QByteArrayView Guid() const
    {
        return m_data.sliced(GUID_OFFSET, GUID_SIZE);
    }

    uint32_t Flags() const
    {
        return Read<uint32_t, 80>();
    }

    int32_t StringTableOffset() const
    {
        return Read<int32_t, 84>();
    }

    int32_t IndexSchemaOffset() const
    {
        return Read<int32_t, 88>();
    }

    int32_t PropertiesOffset() const
    {
        return Read<int32_t, 92>();
    }

    uint16_t ZoomLevels() const
    {
        return Read<uint16_t, 96>();
    }

    uint16_t Reserved() const
    {
        return Read<uint16_t, 98>();
    }

    uint16_t RTreeBranchSize() const
    {
        return Read<uint16_t, 100>();
    }

    uint8_t RTreeAlgorithm() const
    {
        return Read<uint8_t, 102>();
    }

    uint8_t MaxKeyIndexes() const
    {
        return Read<uint8_t, 103>();
    }

    uint32_t KeyIndexMinFeatures() const
    {
        return Read<uint32_t, 104>();
    }

    uint32_t TipCount() const
    {
        return Read<uint32_t, 108>();
    }

    uint32_t MetadataChecksum() const
    {
        return Read<uint32_t, 112>();
    }

    uint32_t TileIndexChecksum() const
    {
        return Read<uint32_t, 116>();
    }

    uint32_t Revision() const
    {
        return ReadSnapshot<uint32_t, 0>();
    }

    int64_t RevisionTimestamp() const
    {
        return ReadSnapshot<int64_t, 8>();
    }

    uint32_t TileIndex() const
    {
        return ReadSnapshot<uint32_t, 24>();
    }

private:
    static constexpr auto HEADER_SIZE = 512;
    static constexpr auto CHECKSUM_OFFSET = 504;
    static constexpr auto GUID_OFFSET = 64;
    static constexpr auto GUID_SIZE = 16;
    static constexpr auto SNAPSHOTS_OFFSET = 128;
    static constexpr auto SNAPSHOT_SIZE = 64;
    static constexpr auto SNAPSHOT_COUNT = 2;

    template <typename T, qsizetype Offset>
    T Read() const
    {
        static_assert(Offset >= 0 && Offset + sizeof(T) <= HEADER_SIZE);
        return qFromLittleEndian<T>(m_data.data() + Offset);
    }

    template <typename T, qsizetype Offset>
    T ReadSnapshot() const
    {
        static_assert(Offset >= 0 && Offset + sizeof(T) <= SNAPSHOT_SIZE);
        return qFromLittleEndian<T>(m_snapshot.data() + Offset);
    }

    QByteArrayView m_data;
    QByteArrayView m_snapshot;
};

}
