#include "RoutingData/GolHeaderView.h"

#include <QByteArray>
#include <gtest/gtest.h>
#include <array>
#include <stdexcept>
#include <type_traits>

namespace {
using RoutingData::GolHeaderView;

static_assert(!std::is_constructible_v<GolHeaderView, QByteArray &&>);

// Synthetic GOL v2 page with two distinct snapshots. Precomputed CRC32C values
// cover the first 504 bytes, including the active snapshot selector.
QByteArray Header(uint8_t active = 0)
{
    QByteArray data(512, '\0');
    auto * bytes = data.data();
    qToLittleEndian<uint32_t>(0x1ce50d6e, bytes);
    qToLittleEndian<uint16_t>(2, bytes + 4);
    bytes[17] = static_cast<char>(active);
    qToLittleEndian<uint32_t>(452000, bytes + 20);
    data.replace(64, 16, "0123456789abcdef");
    bytes = data.data();
    qToLittleEndian<uint32_t>(1, bytes + 80);
    qToLittleEndian<int32_t>(4212, bytes + 84);
    qToLittleEndian<int32_t>(4096, bytes + 88);
    qToLittleEndian<int32_t>(450000, bytes + 92);
    qToLittleEndian<uint16_t>(0x1555, bytes + 96);
    qToLittleEndian<uint16_t>(16, bytes + 100);
    bytes[102] = 2;
    bytes[103] = 8;
    qToLittleEndian<uint32_t>(300, bytes + 104);
    qToLittleEndian<uint32_t>(83508, bytes + 108);
    qToLittleEndian<uint32_t>(0x12345678, bytes + 112);
    qToLittleEndian<uint32_t>(0x90abcdef, bytes + 116);
    for (qsizetype i = 0; i < 2; ++i)
    {
        auto * snapshot = bytes + 128 + i * 64;
        qToLittleEndian<uint32_t>(100 + i, snapshot);
        qToLittleEndian<uint32_t>(88, snapshot + 4);
        qToLittleEndian<int64_t>(1700000000000LL + i, snapshot + 8);
        qToLittleEndian<uint32_t>(123456 + i, snapshot + 24);
        qToLittleEndian<uint32_t>(99, snapshot + 28);
    }
    constexpr std::array<uint32_t, 3> checksums { 0xae80a500, 0xfd96b526, 0x08ac854c };
    qToLittleEndian(checksums.at(active), bytes + 504);
    return data;
}

TEST(GolHeaderView, ReadsUnalignedFieldsAndBorrowsGuid)
{
    const auto storage = QByteArray(1, 'x') + Header();
    const auto page = QByteArrayView(storage).sliced(1);
    const GolHeaderView header(page);
    EXPECT_EQ(header.MetaSectionSize(), 452000u);
    EXPECT_EQ(header.Guid().data(), page.data() + 64);
    EXPECT_EQ(header.Guid(), QByteArrayView("0123456789abcdef"));
    EXPECT_EQ(header.Flags(), 1u);
    EXPECT_EQ(header.StringTableOffset(), 4212);
    EXPECT_EQ(header.IndexSchemaOffset(), 4096);
    EXPECT_EQ(header.PropertiesOffset(), 450000);
    EXPECT_EQ(header.ZoomLevels(), 0x1555);
    EXPECT_EQ(header.Reserved(), 0);
    EXPECT_EQ(header.RTreeBranchSize(), 16);
    EXPECT_EQ(header.RTreeAlgorithm(), 2);
    EXPECT_EQ(header.MaxKeyIndexes(), 8);
    EXPECT_EQ(header.KeyIndexMinFeatures(), 300u);
    EXPECT_EQ(header.TipCount(), 83508u);
    EXPECT_EQ(header.MetadataChecksum(), 0x12345678u);
    EXPECT_EQ(header.TileIndexChecksum(), 0x90abcdefu);
    EXPECT_EQ(header.Revision(), 100u);
    EXPECT_EQ(header.RevisionTimestamp(), 1700000000000LL);
    EXPECT_EQ(header.TileIndex(), 123456u);
}

TEST(GolHeaderView, ReadsSecondSnapshot)
{
    const auto data = Header(1);
    const GolHeaderView header(data);
    EXPECT_EQ(header.Revision(), 101u);
    EXPECT_EQ(header.RevisionTimestamp(), 1700000000001LL);
    EXPECT_EQ(header.TileIndex(), 123457u);
}

TEST(GolHeaderView, ReadsOnlyTheHeaderOfALargerPage)
{
    const auto page = Header(1) + Header(0);
    const GolHeaderView header(page);
    EXPECT_EQ(header.Revision(), 101u);
    EXPECT_EQ(header.Guid().data(), page.constData() + 64);
}

TEST(GolHeaderView, RejectsTruncatedOrInvalidHeaders)
{
    auto data = Header();
    for (qsizetype size = 0; size < data.size(); ++size)
        EXPECT_THROW((void)GolHeaderView(QByteArrayView(data).first(size)), std::runtime_error);
    data[108] = 0;
    EXPECT_THROW((void)GolHeaderView(data), std::runtime_error);
    const auto invalidSnapshot = Header(2);
    EXPECT_THROW((void)GolHeaderView(invalidSnapshot), std::runtime_error);
}
}
