// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: GPL-2.0-only
#include "hopnet-header.h"

#include "ns3/udp-header.h"

#include "ns3/swarm-wire-buffer.h"

#include <algorithm>
#include <array>
#include <span>
#include <vector>

namespace ns3 {
namespace hopnet {

namespace {

/// The longest ant and data header at the default cap, core::Config{}'s, which
/// the module uses. Up to these sizes both formats go through buffers on the
/// stack (#86); a reader given a larger cap takes a vector (WithBytes).
constexpr std::size_t kPathCap = core::Config{}.maxPathLength;
constexpr std::size_t kMaxAntSize =
    core::kAntFixedSize + kPathCap * core::VisitedPath::kHopWireSize;
constexpr std::size_t kMaxDataSize = core::kDataFixedSize + kPathCap * core::kDataNodeSize;

/// The route nodes a data header announces; `fixed` is its fixed part.
uint32_t RouteCount(std::span<const uint8_t> fixed) {
    return fixed[DataHeader::kFixedSize - 2] | (uint32_t{fixed[DataHeader::kFixedSize - 1]} << 8);
}

/// `read` of the first `size` bytes of `p`, on the stack up to `N` of them: a
/// vector holds more, which only a caller with a cap over kPathCap asks for.
template <std::size_t N, typename Read>
auto WithBytes(Ptr<const Packet> p, uint32_t size, Read read) {
    if (size > N) {
        std::vector<uint8_t> bytes(size);
        p->CopyData(bytes.data(), size);
        return read(std::span<const uint8_t>(bytes));
    }
    std::array<uint8_t, N> scratch;
    p->CopyData(scratch.data(), size);
    return read(std::span<const uint8_t>(scratch).first(size));
}

}  // namespace

NS_OBJECT_ENSURE_REGISTERED(DataHeader);

TypeId DataHeader::GetTypeId() {
    static TypeId tid = TypeId("ns3::hopnet::DataHeader")
                            .SetParent<Header>()
                            .SetGroupName("Hopnet")
                            .AddConstructor<DataHeader>();
    return tid;
}

TypeId DataHeader::GetInstanceTypeId() const {
    return GetTypeId();
}

uint32_t DataHeader::GetSerializedSize() const {
    return m_valid ? static_cast<uint32_t>(core::wireSize(m_header)) : m_size;
}

void DataHeader::Serialize(Buffer::Iterator start) const {
    BufferWireWriter w(start);
    core::encode(m_header, w);
}

uint32_t DataHeader::Deserialize(Buffer::Iterator start) {
    // The fixed part, then as many route nodes as it announces (or what is
    // left). A route over the cap is consumed, not kept: it does not decode.
    std::array<uint8_t, kMaxDataSize> scratch;
    const std::span<uint8_t> buf(scratch);
    std::span<const uint8_t> bytes = ReadWireBytes(start, buf, kFixedSize);
    auto n = static_cast<uint32_t>(bytes.size());
    if (n == kFixedSize) {
        const uint32_t more = std::min(start.GetRemainingSize(), 4 * RouteCount(bytes));
        const auto kept = static_cast<uint32_t>(ReadWireBytes(start, buf.subspan(n), more).size());
        start.Next(more - kept);
        bytes = buf.first(n + kept);
        n += more;
    }
    const auto h = core::decodeData(bytes, kPathCap);
    m_valid = h.has_value();
    m_header = h.value_or(core::DataHeader{});
    m_size = n;
    return n;
}

void DataHeader::Print(std::ostream& os) const {
    if (!m_valid) {
        os << "invalid hopnet data header";
        return;
    }
    os << "src=" << m_header.source << " dst=" << m_header.destination
       << " target=" << m_header.target << " travelled=" << m_header.travelled
       << " route=" << m_header.route.size();
}

Ptr<Packet> MakeAntPacket(const core::Ant& ant) {
    if (core::wireSize(ant) > kMaxAntSize) {  // no ant of this module's cores
        std::vector<uint8_t> bytes;
        core::encode(ant, bytes);
        return Create<Packet>(bytes.data(), static_cast<uint32_t>(bytes.size()));
    }
    swarm::core::FixedWireWriter<kMaxAntSize> w;
    core::encode(ant, w);
    return Create<Packet>(w.bytes().data(), static_cast<uint32_t>(w.size()));
}

std::optional<core::Ant> DecodeAntPacket(Ptr<const Packet> p, std::size_t maxPathLength) {
    // Longer than the longest ant allowed: no ant, and nothing is copied.
    if (!p || p->GetSize() == 0 ||
        p->GetSize() > core::kAntFixedSize + maxPathLength * core::VisitedPath::kHopWireSize)
        return std::nullopt;
    return WithBytes<kMaxAntSize>(p, p->GetSize(), [maxPathLength](std::span<const uint8_t> b) {
        return core::decode(b, maxPathLength);
    });
}

namespace {

constexpr uint8_t kUdp = 17;

/// The bytes of `p` from where the DataHeader sits: after the UDP header for
/// UDP, all of it otherwise. Null when a UDP payload has no UDP header.
Ptr<Packet> AtDataHeader(Ptr<const Packet> p, uint8_t protocol) {
    Ptr<Packet> q = p->Copy();
    if (protocol == kUdp) {
        UdpHeader udp;
        if (q->GetSize() < udp.GetSerializedSize()) return nullptr;
        q->RemoveHeader(udp);
    }
    return q;
}

std::optional<LeadingData> ReadLeading(Ptr<const Packet> p, std::size_t maxRouteLength) {
    if (!p || p->GetSize() < DataHeader::kFixedSize) return std::nullopt;
    std::array<uint8_t, DataHeader::kFixedSize> fixed;
    p->CopyData(fixed.data(), DataHeader::kFixedSize);
    const uint32_t count = RouteCount(fixed);
    if (count > maxRouteLength) return std::nullopt;
    const uint32_t size = DataHeader::kFixedSize + 4 * count;
    if (p->GetSize() < size) return std::nullopt;
    const auto h = WithBytes<kMaxDataSize>(p, size, [maxRouteLength](std::span<const uint8_t> b) {
        return core::decodeData(b, maxRouteLength);
    });
    if (!h) return std::nullopt;
    return LeadingData{*h, size};
}

}  // namespace

std::optional<LeadingData> ReadDataHeader(Ptr<const Packet> p, uint8_t protocol,
                                          std::size_t maxRouteLength) {
    if (!p) return std::nullopt;
    return ReadLeading(AtDataHeader(p, protocol), maxRouteLength);
}

Ptr<Packet> AddDataHeader(Ptr<const Packet> payload, uint8_t protocol, const core::DataHeader& h) {
    Ptr<Packet> q = payload->Copy();
    UdpHeader udp;
    const bool udpFirst = protocol == kUdp && q->GetSize() >= udp.GetSerializedSize();
    if (udpFirst) q->RemoveHeader(udp);
    q->AddHeader(DataHeader(h));
    if (udpFirst) q->AddHeader(udp);
    return q;
}

Ptr<Packet> StripDataHeader(Ptr<const Packet> p, uint8_t protocol, uint32_t size) {
    Ptr<Packet> q = p->Copy();
    UdpHeader udp;
    const bool udpFirst = protocol == kUdp && q->GetSize() >= udp.GetSerializedSize();
    if (udpFirst) q->RemoveHeader(udp);
    q->RemoveAtStart(size);
    if (udpFirst) q->AddHeader(udp);
    return q;
}

}  // namespace hopnet
}  // namespace ns3
