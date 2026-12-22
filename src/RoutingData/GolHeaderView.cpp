#include "GolHeaderView.h"

#include <stdexcept>

#include <clarisma/util/Crc32C.h>

namespace RoutingData {

GolHeaderView::GolHeaderView(QByteArrayView page)
    : m_data(CheckedHeader(page))
    , m_snapshot(CheckedSnapshot())
{
}

GolHeaderView::HeaderSpan GolHeaderView::CheckedHeader(QByteArrayView page)
{
    if (page.size() < HEADER_SIZE)
        throw std::runtime_error("Invalid or unsupported GOL header");
    return HeaderSpan(page.data(), HEADER_SIZE);
}

GolHeaderView::SnapshotSpan GolHeaderView::CheckedSnapshot() const
{
    static constexpr auto GOL_MAGIC = uint32_t { 0x1ce50d6e };
    static constexpr auto ACTIVE_SNAPSHOT_OFFSET = std::size_t { 17 };
    static_assert(SNAPSHOTS_OFFSET + SNAPSHOT_SIZE * SNAPSHOT_COUNT <= CHECKSUM_OFFSET);

    if (Magic() != GOL_MAGIC || VersionHigh() != 2 || VersionLow() != 0)
        throw std::runtime_error("Invalid or unsupported GOL header");

    const auto active = Read<uint8_t, ACTIVE_SNAPSHOT_OFFSET>(m_data);
    if (active >= SNAPSHOT_COUNT)
        throw std::runtime_error("Invalid GOL snapshot index");
    if (clarisma::Crc32C::compute(m_data.data(), CHECKSUM_OFFSET) != Read<uint32_t, CHECKSUM_OFFSET>(m_data))
        throw std::runtime_error("Invalid GOL header checksum");

    const auto offset = SNAPSHOTS_OFFSET + static_cast<std::size_t>(active) * SNAPSHOT_SIZE;
    return m_data.subspan(offset).first<SNAPSHOT_SIZE>();
}

}
