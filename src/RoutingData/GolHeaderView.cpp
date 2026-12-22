#include "GolHeaderView.h"

#include <stdexcept>

#include <clarisma/util/Crc32C.h>

namespace RoutingData {

GolHeaderView::GolHeaderView(QByteArrayView page)
    : m_data(page)
{
    static constexpr auto GOL_MAGIC = uint32_t { 0x1ce50d6e };
    static constexpr auto ACTIVE_SNAPSHOT_OFFSET = qsizetype { 17 };
    static_assert(SNAPSHOTS_OFFSET + SNAPSHOT_SIZE * SNAPSHOT_COUNT <= CHECKSUM_OFFSET);

    if (false
        || page.size() < HEADER_SIZE
        || Magic() != GOL_MAGIC
        || VersionHigh() != 2
        || VersionLow() != 0)
        throw std::runtime_error("Invalid or unsupported GOL header");

    const auto active = Read<uint8_t, ACTIVE_SNAPSHOT_OFFSET>();
    if (active >= SNAPSHOT_COUNT)
        throw std::runtime_error("Invalid GOL snapshot index");
    if (clarisma::Crc32C::compute(page.data(), CHECKSUM_OFFSET) != Read<uint32_t, CHECKSUM_OFFSET>())
        throw std::runtime_error("Invalid GOL header checksum");

    m_snapshot = page.sliced(SNAPSHOTS_OFFSET + active * SNAPSHOT_SIZE, SNAPSHOT_SIZE);
}

}
