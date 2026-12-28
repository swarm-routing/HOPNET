// Copyright (c) 2026 Daniel Joppi (https://github.com/swarm-routing)
// SPDX-License-Identifier: GPL-2.0-only
//
// `test.py -s hopnet`. Needs ns-3.42+ (scoped TestCase::Duration).
//
// - core/'s tests (core/test/), one TestCase each, so the debug and sanitized
//   legs run them inside ns-3 as core.yml runs them alone;
// - the two wire formats in ns-3 packets: the ant payload and the DataHeader
//   (right after a UDP header, else in front), roundtrip, and a seeded fuzz
//   of both readers a received packet goes through (org rule 3);
// - the adapter on a static four-node 802.11b chain with zone radius 2: the
//   internal ants build the zones, a packet to the node three hops away (out
//   of the source's zone) waits for an inter-zone discovery and is delivered
//   with the rest;
// - determinism: the same seed gives the same ant and delivery trace, another
//   seed another (org rule 5);
// - the router observer (#40): the same seed gives a byte-identical run with
//   its trace sources connected, they agree with the counters, and the ant
//   kinds are named;
// - the adapter's guards: no core before the protocol starts, malformed
//   control payloads and data headers ignored;
// - the failure half (#95), on small static topologies where a node moves at
//   a fixed time: a packet the MAC returns re-routed at a relay
//   (OnDataUndelivered, ResendData), a local repair at a transit relay that
//   succeeds (Hold, Resume, the notification ant) and one that fails (the
//   repair timer, the error ant, Discard), and the held queue's capacity and
//   timeout (PurgeWaiting); each run twice with the same seed;
// - the node lifecycle (#88): a relay that crashes or shuts down and starts
//   again.
// Through the include path (core/, resolved past the contrib link), not
// "../../core/...": gcov would collapse that beside the link, not its target.
#include "test/hopnet-check.h"
#include "../model/hopnet-header.h"

#include "hopnet-config.h"

#include "ns3/boolean.h"
#include "ns3/config.h"
#include "ns3/double.h"
#include "ns3/hopnet-helper.h"
#include "ns3/hopnet-routing-protocol.h"
#include "ns3/inet-socket-address.h"
#include "ns3/internet-stack-helper.h"
#include "ns3/ipv4-address-helper.h"
#include "ns3/ipv4-l3-protocol.h"
#include "ns3/mobility-helper.h"
#include "ns3/simulator.h"
#include "ns3/socket.h"
#include "ns3/swarm-core-module.h"
#include "ns3/test.h"
#include "ns3/udp-header.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/uinteger.h"
#include "ns3/wifi-helper.h"
#include "ns3/yans-wifi-helper.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace ns3;
using ::hopnet::core::Ant;
using ::hopnet::core::AntType;

namespace {

/// One core/ test function, its failures reported through ns-3.
class HopnetCoreTestCase : public TestCase {
public:
    explicit HopnetCoreTestCase(const ::hopnet::core::test::NamedTest& t)
        : TestCase(std::string("core: ") + t.name), m_test(t) {}

private:
    void DoRun() override {
        ::hopnet::core::test::Checker c;
        m_test.run(c);
        // Each failure prints as "got <file:line: check>, expected ''".
        for (const auto& f : c.failures()) {
            NS_TEST_EXPECT_MSG_EQ(f, std::string(), "core check failed");
        }
    }

    ::hopnet::core::test::NamedTest m_test;
};

std::vector<uint8_t> Bytes(Ptr<const Packet> p) {
    std::vector<uint8_t> b(p->GetSize());
    if (!b.empty()) p->CopyData(b.data(), static_cast<uint32_t>(b.size()));
    return b;
}

Ptr<Packet> FromBytes(const std::vector<uint8_t>& b) {
    if (b.empty()) return Create<Packet>();  // data() may be null
    return Create<Packet>(b.data(), static_cast<uint32_t>(b.size()));
}

constexpr std::size_t kCap = ::hopnet::core::Config{}.maxPathLength;

Ant SampleAnt() {
    Ant a{.type = AntType::ExternalForward,
          .source = 0x0A010001,
          .destination = 0x0A010004,
          .seq = 7,
          .hops = 0,
          .time = 0.006,
          .path = swarm::core::VisitedPath(kCap),
          .target = 0x0A010003,
          .travelled = 2};
    a.path.push(0x0A010001, 0.0);
    a.path.push(0x0A010003, 0.006);
    return a;
}

::hopnet::core::DataHeader SampleData() {
    return {.source = 0x0A010001,
            .destination = 0x0A010004,
            .target = 0x0A010003,
            .travelled = 1,
            .route = {0x0A010001, 0x0A010003, 0x0A010004}};
}

/// SplitMix64, as core/'s tests: the same bytes on every platform.
uint64_t Mix(uint64_t& s) {
    uint64_t z = (s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

class WireTestCase : public TestCase {
public:
    WireTestCase() : TestCase("wire: ants and the data header through ns-3 packets") {}

private:
    void DoRun() override {
        const Ant a = SampleAnt();
        Ptr<Packet> p = ns3::hopnet::MakeAntPacket(a);
        NS_TEST_EXPECT_MSG_EQ(Bytes(p)[0], ::hopnet::core::kWireVersion, "leading version byte");
        const auto back = ns3::hopnet::DecodeAntPacket(p, kCap);
        NS_TEST_ASSERT_MSG_EQ(back.has_value(), true, "the ant decodes");
        NS_TEST_EXPECT_MSG_EQ((*back == a), true, "the same ant back");

        const auto h = SampleData();
        Ptr<Packet> payload = Create<Packet>(64);
        // Not UDP (protocol 0 here): the header goes in front.
        Ptr<Packet> q = ns3::hopnet::AddDataHeader(payload, 0, h);
        NS_TEST_EXPECT_MSG_EQ(q->GetSize(), 64u + 17u + 4u * 3u, "17 bytes + 4 per route node");
        NS_TEST_EXPECT_MSG_EQ(Bytes(q)[0], ::hopnet::core::kDataWireVersion, "version first");
        const auto lead = ns3::hopnet::ReadDataHeader(q, 0, kCap);
        NS_TEST_ASSERT_MSG_EQ(lead.has_value(), true, "the data header reads");
        NS_TEST_EXPECT_MSG_EQ((lead->header == h), true, "the same header back");
        NS_TEST_EXPECT_MSG_EQ(lead->size, 29u, "its size");
        NS_TEST_EXPECT_MSG_EQ(ns3::hopnet::StripDataHeader(q, 0, lead->size)->GetSize(), 64u,
                              "the payload after it");
        ns3::hopnet::DataHeader viaHeader;
        NS_TEST_EXPECT_MSG_EQ(q->Copy()->RemoveHeader(viaHeader), 29u,
                              "RemoveHeader consumes the header");
        NS_TEST_EXPECT_MSG_EQ((viaHeader.IsValid() && viaHeader.Get() == h), true,
                              "the same header through ns3::Header");
        NS_TEST_EXPECT_MSG_EQ(ns3::hopnet::ReadDataHeader(q, 0, 2).has_value(), false,
                              "a route over the cap");

        // The same bytes as the core's codec, which core/test pins (#86).
        std::vector<uint8_t> coded;
        ::hopnet::core::encode(a, coded);
        NS_TEST_EXPECT_MSG_EQ((Bytes(p) == coded), true, "the ant's bytes are the codec's");
        coded.clear();
        ::hopnet::core::encode(h, coded);
        const std::vector<uint8_t> inPacket = Bytes(q);
        NS_TEST_EXPECT_MSG_EQ(std::equal(coded.begin(), coded.end(), inPacket.begin()), true,
                              "the data header's bytes are the codec's");

        // At the Path cap both fit their stack buffers; one more is refused.
        for (const std::size_t n : {kCap, kCap + 1}) {
            auto wide = h;
            wide.route.assign(n, 0x0A010001);
            Ant deep = a;
            deep.path = swarm::core::VisitedPath(n);
            for (std::size_t i = 0; i < n; ++i)
                deep.path.push(0x0A010001, 0.001);
            coded.clear();
            ::hopnet::core::encode(deep, coded);
            NS_TEST_EXPECT_MSG_EQ((Bytes(ns3::hopnet::MakeAntPacket(deep)) == coded), true,
                                  "written either way, a Path of " << n);
            const auto deepBack = ns3::hopnet::DecodeAntPacket(FromBytes(coded), n);
            NS_TEST_EXPECT_MSG_EQ((deepBack && *deepBack == deep), true, "an ant's Path of " << n);
            // A VisitedPath holds one node at least; a cap of 0 still refuses it.
            deep.path = swarm::core::VisitedPath(1);
            for (const std::size_t nodes : {0, 1}) {
                if (nodes == 1) deep.path.push(0x0A010001, 0.001);
                for (const std::size_t cap : {0, 1})
                    NS_TEST_EXPECT_MSG_EQ(
                        ns3::hopnet::DecodeAntPacket(ns3::hopnet::MakeAntPacket(deep), cap)
                            .has_value(),
                        nodes <= cap, "a Path of " << nodes << " under a cap of " << cap);
            }
            NS_TEST_EXPECT_MSG_EQ(ns3::hopnet::DecodeAntPacket(FromBytes(coded), kCap).has_value(),
                                  n == kCap, "refused over the caller's cap");
            Ptr<Packet> wq = ns3::hopnet::AddDataHeader(payload, 0, wide);
            const auto wideLead = ns3::hopnet::ReadDataHeader(wq, 0, n);
            NS_TEST_EXPECT_MSG_EQ((wideLead && wideLead->header == wide), true, "a route of " << n);
            NS_TEST_EXPECT_MSG_EQ(ns3::hopnet::ReadDataHeader(wq, 0, kCap).has_value(), n == kCap,
                                  "refused over the caller's cap");
            ns3::hopnet::DataHeader wideBack;
            NS_TEST_EXPECT_MSG_EQ(wq->RemoveHeader(wideBack), 17u + 4u * n,
                                  "ns3::Header consumes it whole");
            NS_TEST_EXPECT_MSG_EQ(wideBack.IsValid(), n == kCap, "and says whether it is valid");
        }

        // The most a header can announce, with all of it there and with none:
        // consumed as far as it goes, never copied past the stack buffer.
        auto widest = h;
        widest.route.assign(65535, 0x0A010001);
        Ptr<Packet> full = ns3::hopnet::AddDataHeader(payload, 0, widest);
        for (Ptr<Packet> w : {full, full->CreateFragment(0, 17)}) {
            NS_TEST_EXPECT_MSG_EQ(ns3::hopnet::ReadDataHeader(w, 0, kCap).has_value(), false,
                                  "65535 nodes announced: refused");
            ns3::hopnet::DataHeader widestBack;
            const uint32_t size = w->GetSize();
            const uint32_t expected = std::min(size, 17u + 4u * 65535u);
            NS_TEST_EXPECT_MSG_EQ(w->RemoveHeader(widestBack), expected, "consumed");
            NS_TEST_EXPECT_MSG_EQ(widestBack.IsValid(), false, "and invalid");
        }

        // UDP: the header rides right after the UDP header, so a reader of the
        // ports (the harness's control count) still sees the data port.
        Ptr<Packet> datagram = Create<Packet>(64);
        UdpHeader udp;
        udp.SetSourcePort(49153);
        udp.SetDestinationPort(9);
        datagram->AddHeader(udp);
        const std::vector<uint8_t> before = Bytes(datagram);
        Ptr<Packet> u = ns3::hopnet::AddDataHeader(datagram, 17, h);
        UdpHeader seen;
        u->PeekHeader(seen);
        NS_TEST_EXPECT_MSG_EQ(seen.GetDestinationPort(), 9u, "the UDP header stays first");
        NS_TEST_EXPECT_MSG_EQ(Bytes(u)[8], ::hopnet::core::kDataWireVersion,
                              "the data header right after it");
        const auto ul = ns3::hopnet::ReadDataHeader(u, 17, kCap);
        NS_TEST_ASSERT_MSG_EQ(ul.has_value(), true, "read after the UDP header");
        NS_TEST_EXPECT_MSG_EQ((ul->header == h), true, "the same header back");
        NS_TEST_EXPECT_MSG_EQ((Bytes(ns3::hopnet::StripDataHeader(u, 17, ul->size)) == before),
                              true, "stripped: the datagram as it was");
        NS_TEST_EXPECT_MSG_EQ(ns3::hopnet::ReadDataHeader(Create<Packet>(4), 17, kCap).has_value(),
                              false, "shorter than a UDP header");
    }
};

class FuzzTestCase : public TestCase {
public:
    FuzzTestCase() : TestCase("wire: seeded fuzz of the ant and data-header readers") {}

private:
    void DoRun() override {
        std::vector<uint8_t> ant;
        ::hopnet::core::encode(SampleAnt(), ant);
        std::vector<uint8_t> data;
        ::hopnet::core::encode(SampleData(), data);
        uint64_t s = 0x4F9E7;
        uint32_t ants = 0;
        uint32_t datas = 0;
        for (int i = 0; i < 6000; ++i) {
            const std::vector<uint8_t>& valid = (i % 2 == 0) ? ant : data;
            std::vector<uint8_t> b;
            if (i % 3 == 0) {
                b.resize(Mix(s) % 80);  // random bytes
                for (auto& x : b)
                    x = static_cast<uint8_t>(Mix(s));
            } else {  // a valid frame with one byte changed, cut short or extended
                b = valid;
                b[Mix(s) % b.size()] = static_cast<uint8_t>(Mix(s));
                const uint64_t shape = Mix(s) % 3;
                if (shape == 1) b.resize(Mix(s) % b.size());
                if (shape == 2) b.push_back(static_cast<uint8_t>(Mix(s)));
            }
            if (const auto a = ns3::hopnet::DecodeAntPacket(FromBytes(b), kCap)) {
                ++ants;
                std::vector<uint8_t> again;
                ::hopnet::core::encode(*a, again);
                NS_TEST_ASSERT_MSG_EQ((again == b), true, "an accepted ant re-encodes identically");
            }
            if (const auto d = ns3::hopnet::ReadDataHeader(FromBytes(b), 0, kCap)) {
                ++datas;
                std::vector<uint8_t> again;
                ::hopnet::core::encode(d->header, again);
                NS_TEST_ASSERT_MSG_EQ(again.size(), d->size, "the size read is the encoded size");
                NS_TEST_ASSERT_MSG_EQ(
                    (std::vector<uint8_t>(b.begin(), b.begin() + d->size) == again), true,
                    "an accepted header re-encodes identically");
            }
        }
        NS_TEST_EXPECT_MSG_GT(ants, 0u, "the ant fuzz reaches the accepting path");
        NS_TEST_EXPECT_MSG_GT(datas, 0u, "the data fuzz reaches the accepting path");
        NS_TEST_EXPECT_MSG_EQ(ns3::hopnet::DecodeAntPacket(Create<Packet>(), kCap).has_value(),
                              false, "empty ant payload");
        NS_TEST_EXPECT_MSG_EQ(ns3::hopnet::ReadDataHeader(Create<Packet>(16), 0, kCap).has_value(),
                              false, "a payload shorter than the data header");
    }
};

// --- the adapter on a chain ------------------------------------------------------

constexpr uint16_t kDataPort = 9;

/// Places `nodes` on a line 200 m apart, each reaching only its neighbours
/// (250 m range), on 802.11b at 2 Mbit/s.
NetDeviceContainer LineOfWifiNodes(NodeContainer& nodes) {
    MobilityHelper mobility;
    Ptr<ListPositionAllocator> pos = CreateObject<ListPositionAllocator>();
    for (uint32_t i = 0; i < nodes.GetN(); ++i)
        pos->Add(Vector(200.0 * i, 0.0, 0.0));
    mobility.SetPositionAllocator(pos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(nodes);

    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211b);
    wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager", "DataMode",
                                 StringValue("DsssRate2Mbps"), "ControlMode",
                                 StringValue("DsssRate1Mbps"));
    YansWifiChannelHelper channel;
    channel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");
    channel.AddPropagationLoss("ns3::RangePropagationLossModel", "MaxRange", DoubleValue(250.0));
    YansWifiPhyHelper phy;
    phy.SetChannel(channel.Create());
    WifiMacHelper mac;
    mac.SetType("ns3::AdhocWifiMac");
    return wifi.Install(phy, mac, nodes);
}

/// What one chain run observed.
struct ChainRun {
    std::vector<std::string> trace;  ///< ant sends and data receptions, in order
    /// Every IP packet the nodes sent, its bytes (IP header, ant or DataHeader,
    /// transport, payload) folded in order into one FNV-1a digest.
    uint64_t txDigest = 0xcbf29ce484222325ull;
    uint64_t txPackets = 0;
    uint32_t sent = 0;
    uint32_t received = 0;
    std::map<int, uint64_t> ants;       ///< sent, by core::AntType byte
    std::map<int, uint64_t> overheard;  ///< overheard (#5 (s)), by core::AntType byte
    uint32_t interRt0 = 0;              ///< node 0's InterRT records after the run
    uint32_t intraRt1 = 0;              ///< node 1's IntraRT cells
    uint32_t waiting0 = 0;
    // The router observer: the trace sources' own tallies, and the counters.
    uint64_t ctlTx = 0;
    uint64_t ctlRx = 0;
    uint64_t routeAdds = 0;
    uint64_t routeRemoves = 0;
    std::map<int, uint64_t> decisions;  ///< by RouteAction
    uint64_t stateReports = 0;
    swarm::core::RouterStats stats;  ///< SwarmRoutingHelper::CollectStats' aggregate
    std::string internalName;
    std::string externalName;
};

class Chain {
public:
    /// Sets a protocol attribute through the helper, as a script would (#94).
    Chain& With(const std::string& name, const AttributeValue& value) {
        m_attributes.emplace_back(name, value.Copy());
        return *this;
    }

    /// `observe` connects the router observer's trace sources, which must not
    /// change the run (org rule 5).
    ChainRun Run(uint32_t seed, uint32_t packets, bool observe = false) {
        SwarmCoreSeed(seed);
        NodeContainer nodes;
        nodes.Create(4);
        NetDeviceContainer devs = LineOfWifiNodes(nodes);

        HopnetHelper hopnet;
        for (const auto& [name, value] : m_attributes)
            hopnet.Set(name, *value);
        hopnet.Install(nodes);
        Ipv4AddressHelper a;
        a.SetBase("10.1.0.0", "255.255.255.0");
        Ipv4InterfaceContainer ifs = a.Assign(devs);
        // Every stream pinned, so a second run in this process draws as the first.
        int64_t stream = hopnet.AssignStreams(nodes, 0);
        stream += WifiHelper::AssignStreams(devs, stream);
        InternetStackHelper().AssignStreams(nodes, stream);

        m_run = ChainRun{};
        for (uint32_t i = 0; i < 4; ++i) {
            Proto(nodes.Get(i))
                ->TraceConnect("AntTx", std::to_string(i), MakeCallback(&Chain::AntTx, this));
            Proto(nodes.Get(i))
                ->TraceConnect("AntOverheard", std::to_string(i),
                               MakeCallback(&Chain::AntOverheard, this));
        }
        for (uint32_t i = 0; i < 4; ++i) {
            nodes.Get(i)->GetObject<Ipv4L3Protocol>()->TraceConnect(
                "Tx", std::to_string(i), MakeCallback(&Chain::IpTx, this));
        }
        if (observe) {
            for (uint32_t i = 0; i < 4; ++i) {
                Ptr<ns3::hopnet::RoutingProtocol> p = Proto(nodes.Get(i));
                p->TraceConnectWithoutContext("ControlTx", MakeCallback(&Chain::ControlTx, this));
                p->TraceConnectWithoutContext("ControlRx", MakeCallback(&Chain::ControlRx, this));
                p->TraceConnectWithoutContext("RouteChanged",
                                              MakeCallback(&Chain::RouteChanged, this));
                p->TraceConnectWithoutContext("DataDecision",
                                              MakeCallback(&Chain::DataDecision, this));
                p->TraceConnectWithoutContext("StateSize", MakeCallback(&Chain::StateSize, this));
            }
        }
        Ptr<Socket> sink = Socket::CreateSocket(nodes.Get(3), UdpSocketFactory::GetTypeId());
        sink->Bind(InetSocketAddress(Ipv4Address::GetAny(), kDataPort));
        sink->SetRecvCallback(MakeCallback(&Chain::Receive, this));
        m_src = Socket::CreateSocket(nodes.Get(0), UdpSocketFactory::GetTypeId());
        m_dst = ifs.GetAddress(3);
        // The zones form within the first internal-ant periods; data from 3 s.
        for (uint32_t k = 0; k < packets; ++k) {
            Simulator::Schedule(Seconds(3.0 + 0.5 * k), &Chain::Send, this);
        }
        Simulator::Stop(Seconds(4.0 + 0.5 * packets));
        Simulator::Run();
        m_run.interRt0 = Proto(nodes.Get(0))->InterRtRecords();
        m_run.intraRt1 = Proto(nodes.Get(1))->IntraRtCells();
        m_run.waiting0 = Proto(nodes.Get(0))->Waiting();
        m_run.stats = SwarmRoutingHelper::CollectStats(nodes).aggregate;
        m_run.internalName = hopnet.KindName(static_cast<uint8_t>(AntType::InternalForward));
        m_run.externalName = hopnet.KindName(static_cast<uint8_t>(AntType::ExternalForward));
        m_src = nullptr;
        Simulator::Destroy();
        return m_run;
    }

private:
    static Ptr<ns3::hopnet::RoutingProtocol> Proto(Ptr<Node> n) {
        return n->GetObject<ns3::hopnet::RoutingProtocol>();
    }
    void AntTx(std::string node, uint8_t type, bool broadcast) {
        ++m_run.ants[type];
        std::ostringstream os;
        os << Simulator::Now().GetNanoSeconds() << " n" << node << " tx type=" << int{type}
           << (broadcast ? " bcast" : " ucast");
        m_run.trace.push_back(os.str());
    }
    void AntOverheard(std::string node, uint8_t type) {
        ++m_run.overheard[type];
        std::ostringstream os;
        os << Simulator::Now().GetNanoSeconds() << " n" << node << " overheard type=" << int{type};
        m_run.trace.push_back(os.str());
    }
    void IpTx(std::string node, Ptr<const Packet> p, Ptr<Ipv4>, uint32_t) {
        ++m_run.txPackets;
        auto fold = [this](uint8_t b) { m_run.txDigest = (m_run.txDigest ^ b) * 0x100000001b3ull; };
        for (char ch : node)
            fold(static_cast<uint8_t>(ch));
        for (uint8_t b : Bytes(p))
            fold(b);
    }
    void ControlTx(uint8_t, bool, uint32_t) { ++m_run.ctlTx; }
    void ControlRx(uint8_t, uint32_t) { ++m_run.ctlRx; }
    void RouteChanged(Ipv4Address, Ipv4Address, bool added) {
        ++(added ? m_run.routeAdds : m_run.routeRemoves);
    }
    void DataDecision(Ipv4Address, swarm::core::RouteAction a) {
        ++m_run.decisions[static_cast<int>(a)];
    }
    void StateSize(uint32_t, uint32_t) { ++m_run.stateReports; }
    void Send() {
        ++m_run.sent;
        m_src->SendTo(Create<Packet>(64), 0, InetSocketAddress(m_dst, kDataPort));
    }
    void Receive(Ptr<Socket> s) {
        while (Ptr<Packet> p = s->Recv()) {
            ++m_run.received;
            NS_ASSERT_MSG(p->GetSize() == 64, "the DataHeader is off before delivery");
            std::ostringstream os;
            os << Simulator::Now().GetNanoSeconds() << " n3 rx data";
            m_run.trace.push_back(os.str());
        }
    }

    std::vector<std::pair<std::string, Ptr<AttributeValue>>> m_attributes;
    ChainRun m_run;
    Ptr<Socket> m_src;
    Ipv4Address m_dst;
};

constexpr auto kInternal = static_cast<int>(AntType::InternalForward);
constexpr auto kExternal = static_cast<int>(AntType::ExternalForward);
constexpr auto kBackward = static_cast<int>(AntType::Backward);

class ChainDeliveryTestCase : public TestCase {
public:
    ChainDeliveryTestCase()
        : TestCase("adapter: zones, an inter-zone discovery and delivery on a 4-node chain") {}

private:
    void DoRun() override {
        const ChainRun r = Chain().Run(1, 20);
        NS_TEST_ASSERT_MSG_EQ(r.sent, 20u, "packets sent");
        NS_TEST_EXPECT_MSG_GT(r.ants.at(kInternal), 0u, "internal forward ants each period");
        NS_TEST_EXPECT_MSG_GT(r.ants.at(kBackward), 0u, "backward ants");
        NS_TEST_EXPECT_MSG_GT(r.intraRt1, 0u, "node 1 holds IntraRT cells");
        // Node 3 is three hops from node 0, out of its radius-2 zone: an
        // external forward ant finds it and node 0 keeps the InterRT record.
        NS_TEST_EXPECT_MSG_GT(r.ants.at(kExternal), 0u, "an inter-zone discovery");
        NS_TEST_EXPECT_MSG_GT(r.interRt0, 0u, "node 0 keeps an InterRT record for node 3");
        // #5 (s): node 0 overhears node 1 relaying the external ant to node 2.
        NS_TEST_EXPECT_MSG_GT(r.overheard.count(kExternal) ? r.overheard.at(kExternal) : 0u, 0u,
                              "external forward ants overheard");
        // The first packet waits for the discovery and goes with the others.
        NS_TEST_EXPECT_MSG_EQ(r.received, r.sent, "every packet delivered");
        NS_TEST_EXPECT_MSG_EQ(r.waiting0, 0u, "nothing left waiting");
    }
};

/// Every attribute's default is core::Config{}'s, to the bit (#94): the
/// default path runs the core as before, and ns3/ repeats no literal.
class AttributeDefaultsTestCase : public TestCase {
public:
    AttributeDefaultsTestCase() : TestCase("attributes: every default is core::Config{}'s") {}

private:
    void DoRun() override {
        const ::hopnet::core::Config c{};
        Ptr<ns3::hopnet::RoutingProtocol> p = CreateObject<ns3::hopnet::RoutingProtocol>();
        auto uinteger = [&](const std::string& name) {
            UintegerValue v;
            p->GetAttribute(name, v);
            return v.Get();
        };
        auto real = [&](const std::string& name) {
            DoubleValue v;
            p->GetAttribute(name, v);
            return v.Get();
        };
        auto boolean = [&](const std::string& name) {
            BooleanValue v;
            p->GetAttribute(name, v);
            return v.Get();
        };
        NS_TEST_EXPECT_MSG_EQ(uinteger("ZoneRadius"), static_cast<uint64_t>(c.zoneRadius),
                              "ZoneRadius");
        NS_TEST_EXPECT_MSG_EQ(uinteger("AllowedAntLoss"), static_cast<uint64_t>(c.allowedAntLoss),
                              "AllowedAntLoss");
        NS_TEST_EXPECT_MSG_EQ(uinteger("RepairBufferCapacity"),
                              static_cast<uint64_t>(c.repairBufferCapacity),
                              "RepairBufferCapacity");
        const std::vector<std::pair<std::string, double>> reals = {
            {"InternalAntPeriod", c.internalAntPeriod},
            {"Epsilon", c.epsilon},
            {"Evaporation", c.evaporation},
            {"Beta", c.beta},
            {"DefaultHopTime", c.defaultHopTime},
            {"RouteLifetime", c.routeLifetime},
            {"DiscoveryRetryInterval", c.discoveryRetryInterval},
            {"RepairWaitFactor", c.repairWaitFactor},
            {"RepairTimeout", c.repairTimeout},
            {"RepairBufferTimeout", c.repairBufferTimeout},
            {"QueryProcessingDelay", c.queryProcessingDelay},
            {"FloodJitter", c.floodJitter},
        };
        for (const auto& [name, want] : reals) {
            // Exact: the default must be the core's double to the bit.
            NS_TEST_EXPECT_MSG_EQ((real(name) == want), true, name);
        }
        const std::vector<std::pair<std::string, bool>> booleans = {
            {"DeterministicMath", c.deterministicMath},
            {"QueryDetection", c.queryDetection},
            {"QueryOverhearing", c.queryOverhearing},
            {"NoPheromoneIsLinkFailure", c.noPheromoneIsLinkFailure},
            {"ResumeOnZoneRoute", c.resumeOnZoneRoute},
            {"PurgeHeldOnExpiry", c.purgeHeldOnExpiry},
            {"SkipRedundantBackward", c.skipRedundantBackward},
        };
        for (const auto& [name, want] : booleans)
            NS_TEST_EXPECT_MSG_EQ(boolean(name), want, name);
    }
};

/// ZoneRadius reaches the core (#94): at radius 3 node 3 is in node 0's zone
/// on the 4-node chain, so the IntraRT alone carries the flow and no
/// external forward ant is sent (ChainDeliveryTestCase: at the default
/// radius 2 the same flow needs a discovery).
class ZoneRadiusAttributeTestCase : public TestCase {
public:
    ZoneRadiusAttributeTestCase()
        : TestCase("attributes: ZoneRadius 3 puts a 3-hop destination in the zone") {}

private:
    void DoRun() override {
        const ChainRun r = Chain().With("ZoneRadius", UintegerValue(3)).Run(1, 20);
        NS_TEST_ASSERT_MSG_EQ(r.sent, 20u, "packets sent");
        NS_TEST_EXPECT_MSG_EQ(r.ants.count(kExternal), 0u, "no external forward ant");
        NS_TEST_EXPECT_MSG_EQ(r.interRt0, 0u, "no InterRT record at node 0");
        NS_TEST_EXPECT_MSG_GT(r.received, 0u, "the flow reaches node 3 through the zone");
    }
};

class DeterminismTestCase : public TestCase {
public:
    DeterminismTestCase() : TestCase("determinism: same seed same trace, another seed another") {}

private:
    void DoRun() override {
        const ChainRun a = Chain().Run(1, 10);
        const ChainRun b = Chain().Run(1, 10);
        const ChainRun c = Chain().Run(2, 10);
        NS_TEST_ASSERT_MSG_GT(a.trace.size(), 0u, "something happened");
        NS_TEST_EXPECT_MSG_EQ((a.trace == b.trace), true, "seed 1 twice: identical");
        NS_TEST_EXPECT_MSG_EQ(a.txDigest, b.txDigest, "seed 1 twice: every packet byte-identical");
        // The first internal ant of each node and the roulette are drawn from
        // the seeded stream, so another seed gives another trace.
        NS_TEST_EXPECT_MSG_EQ((a.trace != c.trace), true, "seed 2: a different trace");
    }
};

class ObserverTestCase : public TestCase {
public:
    ObserverTestCase()
        : TestCase("observer: trace sources and counters, same run with and without them") {}

private:
    void DoRun() override {
        const ChainRun plain = Chain().Run(1, 20);
        ChainRun seen = Chain().Run(1, 20, true);
        NS_TEST_ASSERT_MSG_GT(plain.trace.size(), 0u, "something happened");
        NS_TEST_EXPECT_MSG_EQ((seen.trace == plain.trace), true,
                              "same seed: the same ant and delivery trace");
        NS_TEST_EXPECT_MSG_GT(plain.txPackets, 0u, "packets on the air");
        NS_TEST_EXPECT_MSG_EQ(seen.txPackets, plain.txPackets, "the same packets sent");
        NS_TEST_EXPECT_MSG_EQ(seen.txDigest, plain.txDigest,
                              "same seed: every packet byte-identical with the trace sources "
                              "connected");
        NS_TEST_EXPECT_MSG_EQ(seen.received, plain.received, "same deliveries");

        uint64_t antsSent = 0;
        for (const auto& [type, n] : seen.ants)
            antsSent += n;
        NS_TEST_EXPECT_MSG_EQ(seen.ctlTx, antsSent, "ControlTx per ant sent");
        NS_TEST_EXPECT_MSG_GT(seen.ctlRx, 0u, "ants received");
        NS_TEST_EXPECT_MSG_GT(seen.routeAdds, 0u, "routes added");
        NS_TEST_EXPECT_MSG_GT(seen.stateReports, 0u, "the footprint reported");
        NS_TEST_EXPECT_MSG_EQ(seen.decisions[static_cast<int>(swarm::core::RouteAction::Deliver)],
                              seen.received, "a Deliver per packet received");

        // The counters are kept with or without trace sources connected.
        NS_TEST_EXPECT_MSG_EQ((seen.stats == plain.stats), true,
                              "counters do not depend on traces");
        const auto internal = seen.stats.control.find(static_cast<uint8_t>(kInternal));
        NS_TEST_ASSERT_MSG_EQ((internal != seen.stats.control.end()), true,
                              "internal forward ants counted");
        NS_TEST_EXPECT_MSG_EQ(internal->second.txPackets, seen.ants.at(kInternal),
                              "internal forward ants sent");
        NS_TEST_EXPECT_MSG_EQ(seen.stats.routeAdds, seen.routeAdds, "route adds");
        NS_TEST_EXPECT_MSG_EQ(seen.stats.routeRemoves, seen.routeRemoves, "route removes");
        NS_TEST_EXPECT_MSG_EQ(seen.internalName, "InternalForward", "kind names are registered");
        NS_TEST_EXPECT_MSG_EQ(seen.externalName, "ExternalForward", "kind names are registered");
    }
};

// --- the adapter's guards, through its hooks --------------------------------------

/// ns3::hopnet::RoutingProtocol with its protected hooks callable from a test.
class ProbeProtocol : public ns3::hopnet::RoutingProtocol {
public:
    static TypeId GetTypeId();
    /// RecvControl of a payload from the one-hop neighbour `from`.
    void Control(Ptr<Packet> p, Ipv4Address from) { RecvControl(p, from, Ipv4Address()); }
};

NS_OBJECT_ENSURE_REGISTERED(ProbeProtocol);

TypeId ProbeProtocol::GetTypeId() {
    static TypeId tid = TypeId("ns3::hopnettest::ProbeProtocol")
                            .SetParent<ns3::hopnet::RoutingProtocol>()
                            .SetGroupName("Hopnet")
                            .AddConstructor<ProbeProtocol>();
    return tid;
}

class AdapterGuardsTestCase : public TestCase {
public:
    AdapterGuardsTestCase() : TestCase("adapter: idle protocol, malformed ants ignored") {}

private:
    void DoRun() override {
        std::vector<uint8_t> ant;
        ::hopnet::core::encode(SampleAnt(), ant);

        // Before the protocol starts there are no cores: a control payload is
        // ignored, and nothing is held.
        Ptr<ProbeProtocol> idle = CreateObject<ProbeProtocol>();
        idle->Control(FromBytes(ant), Ipv4Address("10.1.0.2"));
        NS_TEST_EXPECT_MSG_EQ(idle->Waiting(), 0u, "idle: nothing held");
        NS_TEST_EXPECT_MSG_EQ(idle->IntraRtCells(), 0u, "idle: no IntraRT");

        // Two neighbours, both running the probe (node 0 at 10.1.0.1).
        SwarmCoreSeed(1);
        NodeContainer nodes;
        nodes.Create(2);
        NetDeviceContainer devs = LineOfWifiNodes(nodes);
        SwarmRoutingHelper probe("ns3::hopnettest::ProbeProtocol");
        probe.Install(nodes);
        Ipv4AddressHelper a;
        a.SetBase("10.1.0.0", "255.255.255.0");
        Ipv4InterfaceContainer ifs = a.Assign(devs);
        probe.AssignStreams(nodes, 0);
        Ptr<ProbeProtocol> p0 = nodes.Get(0)->GetObject<ProbeProtocol>();
        const Ipv4Address n1 = ifs.GetAddress(1);

        // Before any internal ant (all are due within the first second), a
        // malformed payload changes nothing: a wrong version, a short one.
        Simulator::Schedule(MilliSeconds(1), [&]() {
            const uint32_t cells = p0->IntraRtCells();
            std::vector<uint8_t> wrong = ant;
            wrong[0] = ::hopnet::core::kWireVersion + 1;
            p0->Control(FromBytes(wrong), n1);
            p0->Control(Create<Packet>(3), n1);
            NS_TEST_EXPECT_MSG_EQ(p0->IntraRtCells(), cells, "no cell from a bad ant");
            NS_TEST_EXPECT_MSG_EQ(p0->InterRtRecords(), 0u, "no record from a bad ant");
        });
        Simulator::Stop(Seconds(3.0));
        Simulator::Run();
        // The internal ants made the two nodes neighbours.
        NS_TEST_EXPECT_MSG_GT(p0->IntraRtCells(), 0u, "neighbours found by internal ants");
        Simulator::Destroy();
    }
};

/// The DeterministicMath attribute reaches the core's Config, at each value
/// and by default (docs/fidelity.md, "Deterministic math").
class DeterministicMathTestCase : public TestCase {
public:
    DeterministicMathTestCase()
        : TestCase("adapter: DeterministicMath reaches the core's config") {}

private:
    static bool CoreValue(bool set, bool value) {
        // The declaring TypeId: older ns-3 releases search only the named one.
        // The last case sets true again, restoring the global default.
        const std::string name = "ns3::hopnet::RoutingProtocol::DeterministicMath";
        if (set) {
            Config::SetDefault(name, BooleanValue(value));
        }
        SwarmCoreSeed(1);
        NodeContainer nodes;
        nodes.Create(2);
        NetDeviceContainer devs = LineOfWifiNodes(nodes);
        SwarmRoutingHelper probe("ns3::hopnettest::ProbeProtocol");
        probe.Install(nodes);
        Ipv4AddressHelper a;
        a.SetBase("10.1.0.0", "255.255.255.0");
        a.Assign(devs);
        probe.AssignStreams(nodes, 0);
        Ptr<ProbeProtocol> p0 = nodes.Get(0)->GetObject<ProbeProtocol>();
        Simulator::Stop(Seconds(0.1));
        Simulator::Run();
        const bool got = p0->CoreDeterministicMath();
        Simulator::Destroy();
        return got;
    }

    void DoRun() override {
        NS_TEST_EXPECT_MSG_EQ(CoreValue(false, false), true, "default: on");
        NS_TEST_EXPECT_MSG_EQ(CoreValue(true, false), false, "attribute false reaches the core");
        NS_TEST_EXPECT_MSG_EQ(CoreValue(true, true), true, "attribute true reaches the core");
    }
};

class InputGuardsTestCase : public TestCase {
public:
    InputGuardsTestCase()
        : TestCase("adapter: short UDP payloads, subnet broadcasts and data from no known hop") {}

private:
    void DoRun() override {
        SwarmCoreSeed(1);
        NodeContainer nodes;
        nodes.Create(2);
        NetDeviceContainer devs = LineOfWifiNodes(nodes);
        HopnetHelper hopnet;
        hopnet.Install(nodes);
        Ipv4AddressHelper a;
        a.SetBase("10.1.0.0", "255.255.255.0");
        a.Assign(devs);
        Ptr<ns3::hopnet::RoutingProtocol> p1 =
            nodes.Get(1)->GetObject<ns3::hopnet::RoutingProtocol>();
        Simulator::Schedule(MilliSeconds(1), [this, p1, devs]() {
            const auto ucb = MakeCallback(&InputGuardsTestCase::Unicast, this);
            const auto mcb = MakeCallback(&InputGuardsTestCase::Multicast, this);
            const auto lcb = MakeCallback(&InputGuardsTestCase::Deliver, this);
            const auto ecb = MakeCallback(&InputGuardsTestCase::Error, this);
            Ipv4Header h;
            h.SetSource(Ipv4Address("10.1.0.1"));
            h.SetProtocol(17);
            h.SetTtl(64);
            // Three bytes of "UDP" for another node: no UDP header to peek, no
            // DataHeader: refused, nothing read past the payload.
            h.SetDestination(Ipv4Address("10.1.0.3"));
            m_shortTaken = p1->RouteInput(Create<Packet>(3), h, devs.Get(1), ucb, mcb, lcb, ecb);
            // A subnet-directed broadcast: the base's, delivered locally.
            h.SetDestination(Ipv4Address("10.1.0.255"));
            Ptr<Packet> b = Create<Packet>(16);
            UdpHeader udp;
            udp.SetSourcePort(49153);
            udp.SetDestinationPort(9);
            b->AddHeader(udp);
            p1->RouteInput(b, h, devs.Get(1), ucb, mcb, lcb, ecb);
            // A data packet from the radio with node 1 as its Source: without a
            // previous hop it would pass for node 1's own (#386), so it is
            // refused; with one the core decides.
            h.SetDestination(Ipv4Address("10.1.0.3"));
            auto at = [](const char* s) { return ToNodeAddress(Ipv4Address(s)); };
            const ::hopnet::core::DataHeader claims{.source = at("10.1.0.2"),
                                                    .destination = at("10.1.0.3"),
                                                    .target = at("10.1.0.3"),
                                                    .travelled = 1};
            Ptr<Packet> d = Create<Packet>(16);
            d->AddHeader(udp);
            d = ns3::hopnet::AddDataHeader(d, 17, claims);
            m_untaggedTaken = p1->RouteInput(d, h, devs.Get(1), ucb, mcb, lcb, ecb);
            m_untaggedHeld = p1->Waiting();
            d->AddPacketTag(SwarmPrevHopTag(Ipv4Address("10.1.0.1")));
            m_taggedTaken = p1->RouteInput(d, h, devs.Get(1), ucb, mcb, lcb, ecb);
        });
        Simulator::Stop(MilliSeconds(10));
        Simulator::Run();
        Simulator::Destroy();
        NS_TEST_EXPECT_MSG_EQ(m_shortTaken, false, "the short packet is refused");
        NS_TEST_EXPECT_MSG_EQ(m_delivered, 1u, "the subnet broadcast delivered by the base");
        NS_TEST_EXPECT_MSG_EQ(m_untaggedTaken, false, "no previous hop: refused");
        NS_TEST_EXPECT_MSG_EQ(m_untaggedHeld, 0u, "and not held as this node's own");
        NS_TEST_EXPECT_MSG_EQ(m_taggedTaken, true, "with one: taken");
    }

    void Unicast(Ptr<Ipv4Route>, Ptr<const Packet>, const Ipv4Header&) {}
    void Multicast(Ptr<Ipv4MulticastRoute>, Ptr<const Packet>, const Ipv4Header&) {}
    void Deliver(Ptr<const Packet>, const Ipv4Header&, uint32_t) { ++m_delivered; }
    void Error(Ptr<const Packet>, const Ipv4Header&, Socket::SocketErrno) {}

    bool m_shortTaken = true;
    bool m_untaggedTaken = true;
    bool m_taggedTaken = false;
    uint32_t m_untaggedHeld = 1;
    uint32_t m_delivered = 0;
};

// --- the adapter's failure half: links that break (#95) ---------------------------

constexpr auto kNotification = static_cast<int>(AntType::Notification);
constexpr auto kError = static_cast<int>(AntType::Error);
constexpr auto kQueue = static_cast<int>(swarm::core::RouteAction::Queue);
constexpr auto kDiscardPending = static_cast<int>(swarm::core::RouteAction::DiscardPending);

/// A node, an ant or action byte: the key of FieldRun's tallies.
using NodeKind = std::pair<uint32_t, int>;

/// One node at one Field::Sample checkpoint.
struct Checkpoint {
    uint32_t waiting = 0;  ///< Waiting()
    uint32_t interRt = 0;  ///< InterRtRecords()
    uint32_t cells = 0;    ///< IntraRtCells()
    uint32_t queries = 0;  ///< QueriesDetected()
    uint64_t drops = 0;    ///< the node's routeErrorDrops so far
};

/// What one run of a Field observed. Per node, keyed by its index; times in ns.
struct FieldRun {
    std::vector<std::string>
        trace;  ///< ant sends and receptions, data decisions, drops, deliveries
    /// Every packet the nodes' IPv4 `Tx` trace saw (loopback included), as
    /// ChainRun's: the IP layer's output, not MAC transmission attempts.
    uint64_t txDigest = 0xcbf29ce484222325ull;
    uint32_t sent = 0;
    uint32_t received = 0;
    uint32_t receivedAfterBreak = 0;         ///< sent at or after the last Move
    std::vector<int64_t> receivedAt;         ///< when each packet was received
    std::set<uint64_t> receivedUids;         ///< and its uid
    std::map<NodeKind, uint64_t> antTx;      ///< AntTx (node, core::AntType byte)
    std::map<NodeKind, uint64_t> antRx;      ///< ControlRx (node, kind)
    std::map<NodeKind, uint64_t> decisions;  ///< DataDecision (node, RouteAction)
    std::map<NodeKind, int64_t> firstAntTx;
    std::map<NodeKind, int64_t> firstAntRx;
    std::map<NodeKind, int64_t> firstDecision;
    /// Ipv4L3Protocol's Drop trace with DROP_ROUTE_ERROR: a data packet dropped
    /// through the stack's error callback (DropData).
    std::map<uint32_t, uint64_t> routeErrorDrops;
    /// Flow packets a node put on the air more than once (the same packet uid
    /// again: ResendData after OnDataUndelivered), and how many of them the
    /// destination received.
    std::map<uint32_t, uint64_t> resent;
    uint32_t resentDelivered = 0;
    /// The uid of every flow packet, in the order sent, and each one dropped
    /// through the error callback (time, uid).
    std::vector<uint64_t> sentUids;
    std::vector<std::pair<int64_t, uint64_t>> dropped;
    /// The DataHeader route of every flow packet the source sent to a
    /// neighbour (time, route).
    std::vector<std::pair<int64_t, std::vector<swarm::core::NodeAddress>>> srcRoutesSent;
    std::map<uint32_t, uint32_t> maxWaiting;  ///< Waiting(), sampled every 10 ms
    std::map<uint32_t, uint32_t> waiting;     ///< Waiting() at the end
    std::map<uint32_t, uint32_t> interRt;     ///< InterRtRecords() at the end
    /// RouteChanged at the flow's source for the flow's destination: (time, added).
    std::vector<std::pair<int64_t, bool>> srcRoutes;
    /// IntraRtCells() of the node MaybeCrash crashed, once that event is over.
    std::optional<uint32_t> cellsAfterCrash;
    int64_t crashedAt = -1;   ///< when MaybeCrash did
    uint32_t udpAtCrash = 0;  ///< UDP packets that node still sent at that instant
    std::map<std::pair<double, uint32_t>, Checkpoint> samples;  ///< (time s, node)
};

uint64_t Count(const std::map<NodeKind, uint64_t>& m, uint32_t node, int kind) {
    const auto it = m.find({node, kind});
    return it == m.end() ? 0 : it->second;
}

/// Static nodes at given positions on 802.11b with a 250 m range (as the
/// chain), a UDP flow, and links broken at fixed times by moving a node (#95).
/// Same seed, same run (org rule 5).
class Field {
public:
    explicit Field(std::vector<Vector> positions) : m_positions(std::move(positions)) {}
    Field& With(const std::string& name, const AttributeValue& value) {
        m_attributes.emplace_back(name, value.Copy());
        return *this;
    }
    /// `packets` from node `src` to node `dst` (dst < 0: to an address no node
    /// has), one every `interval` seconds from `start`.
    Field& Flow(uint32_t src, int dst, double start, double interval, uint32_t packets) {
        m_src = src;
        m_dstIndex = dst;
        m_start = start;
        m_interval = interval;
        m_packets = packets;
        return *this;
    }
    /// One more flow packet at `t`, besides Flow's.
    Field& SendAt(double t) {
        m_extra.push_back(t);
        return *this;
    }
    /// A packet of node `node`'s own to the flow's destination at `t`.
    Field& SendFrom(double t, uint32_t node) {
        m_own.emplace_back(t, node);
        return *this;
    }
    /// At `t`, node `node` moves to `to`: its links to nodes now out of range break.
    Field& Move(double t, uint32_t node, Vector to) {
        m_moves.push_back({t, node, to});
        return *this;
    }
    /// At `t`, node `node` moves 10 km away: every link it had breaks.
    Field& Break(double t, uint32_t node) {
        return Move(t, node, Vector(10000.0 + 1000.0 * node, 10000.0, 0.0));
    }
    /// Node `node` shuts down at `down` and starts again at `up` (the base's lifecycle, #43).
    Field& Restart(double down, double up, uint32_t node) {
        m_restarts.push_back({down, up, node});
        return *this;
    }
    /// At `t`, `op` on node `node` as SwarmLifecycleHelper does it: the
    /// protocol, its interfaces and its radio (#88).
    Field& Lifecycle(double t, uint32_t node, SwarmLifecycleOp op) {
        m_lifecycle.push_back({t, node, op});
        return *this;
    }
    /// Node `node` crashes inside the AntTx trace of its first ant of `type` at
    /// or after `t`, and starts `down` seconds later (0: at once, still inside
    /// the trace; negative: never).
    Field& CrashInAntTx(double t, uint32_t node, AntType type, double down = -1.0) {
        m_crashIn = {t, node, static_cast<int>(type), down};
        return *this;
    }
    /// Node `node` crashes for good inside the first error callback of a data
    /// packet it drops.
    Field& CrashInDrop(uint32_t node) {
        m_crashIn = {0.0, node, kInDrop, -1.0};
        return *this;
    }
    /// Node `node` crashes inside the DataDecision trace of the first data
    /// packet it decides about; `down` as in CrashInAntTx.
    Field& CrashInDataDecision(uint32_t node, double down = -1.0) {
        m_crashIn = {0.0, node, kInDecision, down};
        return *this;
    }
    /// Node `node` crashes and starts again inside the ControlTx trace, which
    /// the core reports before the ant is sent, of the first ant from `t` on.
    Field& CrashInControlTx(double t, uint32_t node) {
        m_crashIn = {t, node, kInControlTx, 0.0};
        return *this;
    }
    /// Node `node` crashes inside the ControlRx trace of the first ant of
    /// `type` it receives from `t` on; `down` as in CrashInAntTx.
    Field& CrashInControlRx(double t, uint32_t node, AntType type, double down = -1.0) {
        m_crashIn = {t, node, kInControlRx - static_cast<int>(type), down};
        return *this;
    }
    /// Node `node` crashes inside the first RouteChanged trace from `t` on that
    /// reports a route added, or lost; `down` as in CrashInAntTx.
    Field& CrashInRouteChanged(double t, uint32_t node, bool added, double down = -1.0) {
        m_crashIn = {t, node, added ? kInRouteAdded : kInRouteLost, down};
        return *this;
    }
    /// The trace that crashes and restarts a node then hands it a data packet,
    /// still inside the trace, whose next Path node is unknown.
    Field& DataAfterRestart() {
        m_dataAfterRestart = true;
        return *this;
    }
    /// The first route the crashed node's own reset then reports lost hands it
    /// that packet, after one more crash and restart if `again`.
    Field& DataInReset(bool again) {
        m_dataInReset = again;
        return *this;
    }
    /// Inside the AntTx trace of node `node`'s first notification ant, which a
    /// repair's end sends (`early`: inside its ControlTx trace, which the core
    /// fires before the adapter sees the outcome), node `away` moves 10 km off and a data packet arrives
    /// from node 0 whose next Path node is unknown: it starts the next repair.
    Field& RepairAgainInNotification(uint32_t node, uint32_t away, bool early) {
        m_repairAgain = {node, away};
        m_repairAgainEarly = early;
        return *this;
    }
    /// Node `node` crashes for good inside the AntOverheard trace of the first
    /// external forward ant it overhears.
    /// Takes the node down inside one of the core's five trace sources, by name.
    Field& DownInCoreTrace(double t, uint32_t node, const std::string& source, bool shutdown,
                           double down) {
        const std::map<std::string, int> where{{"ControlTx", kInControlTx},
                                               {"ControlRx", kInControlRx},
                                               {"RouteChanged", kInRouteLost},
                                               {"DataDecision", kInDecision},
                                               {"StateSize", kInStateSize}};
        m_crashIn = {t, node, where.at(source), down, shutdown};
        return *this;
    }
    Field& CrashInAntOverheard(uint32_t node) {
        m_crashIn = {0.0, node, kInOverheard, -1.0};
        return *this;
    }
    /// Shuts node `node` down before the simulation runs.
    Field& ShutdownBeforeRun(uint32_t node) {
        m_downBeforeRun = node;
        return *this;
    }
    /// Records node `node` at `t` (FieldRun::samples).
    Field& Sample(double t, uint32_t node) {
        m_checkpoints.emplace_back(t, node);
        return *this;
    }

    FieldRun Run(uint32_t seed, double stop) {
        SwarmCoreSeed(seed);
        const auto n = static_cast<uint32_t>(m_positions.size());
        NodeContainer nodes;
        nodes.Create(n);
        MobilityHelper mobility;
        Ptr<ListPositionAllocator> pos = CreateObject<ListPositionAllocator>();
        for (const Vector& v : m_positions)
            pos->Add(v);
        mobility.SetPositionAllocator(pos);
        mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
        mobility.Install(nodes);
        WifiHelper wifi;
        wifi.SetStandard(WIFI_STANDARD_80211b);
        wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager", "DataMode",
                                     StringValue("DsssRate2Mbps"), "ControlMode",
                                     StringValue("DsssRate1Mbps"));
        YansWifiChannelHelper channel;
        channel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");
        channel.AddPropagationLoss("ns3::RangePropagationLossModel", "MaxRange",
                                   DoubleValue(250.0));
        YansWifiPhyHelper phy;
        phy.SetChannel(channel.Create());
        WifiMacHelper mac;
        mac.SetType("ns3::AdhocWifiMac");
        NetDeviceContainer devs = wifi.Install(phy, mac, nodes);

        HopnetHelper hopnet;
        for (const auto& [name, value] : m_attributes)
            hopnet.Set(name, *value);
        hopnet.Install(nodes);
        Ipv4AddressHelper a;
        a.SetBase("10.1.0.0", "255.255.255.0");
        Ipv4InterfaceContainer ifs = a.Assign(devs);
        int64_t stream = hopnet.AssignStreams(nodes, 0);
        stream += WifiHelper::AssignStreams(devs, stream);
        InternetStackHelper().AssignStreams(nodes, stream);

        m_run = FieldRun{};
        m_crashArmed = m_crashIn.has_value();
        m_dataInResetArmed = m_dataInReset.has_value();
        m_repairAgainArmed = m_repairAgain.has_value();
        m_nodes = nodes;
        m_dst = m_dstIndex >= 0 ? ifs.GetAddress(static_cast<uint32_t>(m_dstIndex))
                                : Ipv4Address("10.1.0.250");
        m_breakAt = Seconds(0);  // the last move breaks the link a case is about
        for (const auto& m : m_moves)
            m_breakAt = std::max(m_breakAt, Seconds(m.t));
        m_uids.clear();
        m_resentUids.clear();
        for (uint32_t i = 0; i < n; ++i) {
            const std::string ctx = std::to_string(i);
            Ptr<ns3::hopnet::RoutingProtocol> p = Proto(i);
            p->TraceConnect("AntTx", ctx, MakeCallback(&Field::AntTx, this));
            p->TraceConnect("ControlTx", ctx, MakeCallback(&Field::ControlTx, this));
            p->TraceConnect("ControlRx", ctx, MakeCallback(&Field::ControlRx, this));
            p->TraceConnect("AntOverheard", ctx, MakeCallback(&Field::AntOverheard, this));
            p->TraceConnect("DataDecision", ctx, MakeCallback(&Field::DataDecision, this));
            p->TraceConnect("RouteChanged", ctx, MakeCallback(&Field::RouteChanged, this));
            p->TraceConnect("StateSize", ctx, MakeCallback(&Field::StateSize, this));
            Ptr<Ipv4L3Protocol> l3 = nodes.Get(i)->GetObject<Ipv4L3Protocol>();
            l3->TraceConnect("Tx", ctx, MakeCallback(&Field::IpTx, this));
            l3->TraceConnect("Drop", ctx, MakeCallback(&Field::IpDrop, this));
        }
        if (m_dstIndex >= 0) {
            Ptr<Socket> sink = Socket::CreateSocket(nodes.Get(static_cast<uint32_t>(m_dstIndex)),
                                                    UdpSocketFactory::GetTypeId());
            sink->Bind(InetSocketAddress(Ipv4Address::GetAny(), kDataPort));
            sink->SetRecvCallback(MakeCallback(&Field::Receive, this));
        }
        m_srcSocket = Socket::CreateSocket(nodes.Get(m_src), UdpSocketFactory::GetTypeId());
        for (uint32_t k = 0; k < m_packets; ++k)
            Simulator::Schedule(Seconds(m_start + m_interval * k), &Field::Send, this);
        for (double t : m_extra)
            Simulator::Schedule(Seconds(t), &Field::Send, this);
        for (const auto& [t, node] : m_own) {
            Ptr<Socket> s = Socket::CreateSocket(nodes.Get(node), UdpSocketFactory::GetTypeId());
            Simulator::Schedule(Seconds(t), [this, s] { SendOn(s); });
        }
        for (const auto& m : m_moves) {
            Ptr<MobilityModel> mm = nodes.Get(m.node)->GetObject<MobilityModel>();
            Simulator::Schedule(Seconds(m.t), [mm, to = m.to] { mm->SetPosition(to); });
        }
        for (const auto& r : m_restarts) {
            Simulator::Schedule(Seconds(r.down), [this, i = r.node] { Proto(i)->Shutdown(); });
            Simulator::Schedule(Seconds(r.up), [this, i = r.node] { Proto(i)->Start(); });
        }
        for (const auto& l : m_lifecycle)
            SwarmLifecycleHelper().Schedule(Seconds(l.t), nodes.Get(l.node), l.op);
        for (const auto& [t, node] : m_checkpoints) {
            Simulator::Schedule(Seconds(t), [this, t, node] {
                m_run.samples[{t, node}] = {Proto(node)->Waiting(), Proto(node)->InterRtRecords(),
                                            Proto(node)->IntraRtCells(),
                                            Proto(node)->QueriesDetected(),
                                            m_run.routeErrorDrops[node]};
            });
        }
        for (Time t = MilliSeconds(10); t < Seconds(stop); t += MilliSeconds(10)) {
            Simulator::Schedule(t, [this, n] {
                for (uint32_t i = 0; i < n; ++i)
                    m_run.maxWaiting[i] = std::max(m_run.maxWaiting[i], Proto(i)->Waiting());
            });
        }
        if (m_downBeforeRun) Proto(*m_downBeforeRun)->Shutdown();
        Simulator::Stop(Seconds(stop));
        Simulator::Run();
        for (uint32_t i = 0; i < n; ++i) {
            m_run.waiting[i] = Proto(i)->Waiting();
            m_run.interRt[i] = Proto(i)->InterRtRecords();
        }
        m_srcSocket = nullptr;
        m_nodes = NodeContainer();
        Simulator::Destroy();
        return m_run;
    }

private:
    struct Moved {
        double t;
        uint32_t node;
        Vector to;
    };
    struct Restarted {
        double down;
        double up;
        uint32_t node;
    };

    struct Operated {
        double t;
        uint32_t node;
        SwarmLifecycleOp op;
    };

    static constexpr int kInDrop = -1;
    static constexpr int kInDecision = -2;
    static constexpr int kInOverheard = -3;
    static constexpr int kInControlTx = -4;
    static constexpr int kInRouteAdded = -5;
    static constexpr int kInRouteLost = -6;
    static constexpr int kInStateSize = -7;
    static constexpr int kInControlRx = -10;  ///< minus the ant's type
    struct CrashedIn {
        double t;
        uint32_t node;
        int where;  ///< an ant's type (AntTx), or one of the kIn* above
        double down;
        bool shutdown = false;  ///< Shutdown() instead of Crash()
    };

    void MaybeCrash(uint32_t node, int where) {
        if (!m_crashArmed || node != m_crashIn->node || where != m_crashIn->where ||
            Simulator::Now() < Seconds(m_crashIn->t))
            return;
        m_crashArmed = false;
        Ptr<ns3::hopnet::RoutingProtocol> p = Proto(node);
        Log(std::to_string(node), "crash");
        m_run.crashedAt = Now();
        if (m_crashIn->shutdown)
            p->Shutdown();
        else
            p->Crash();
        if (m_crashIn->down > 0.0)
            Simulator::Schedule(Seconds(m_crashIn->down), [p] { p->Start(); });
        else if (m_crashIn->down == 0.0)
            p->Start();
        if (m_dataAfterRestart) InjectUnroutable(node, 0);
        Simulator::ScheduleNow([this, p] { m_run.cellsAfterCrash = p->IntraRtCells(); });
    }

    static uint32_t Index(const std::string& context) {
        return static_cast<uint32_t>(std::stoul(context));
    }
    static int64_t Now() { return Simulator::Now().GetNanoSeconds(); }
    Ptr<ns3::hopnet::RoutingProtocol> Proto(uint32_t i) const {
        return m_nodes.Get(i)->GetObject<ns3::hopnet::RoutingProtocol>();
    }
    void Log(const std::string& node, const std::string& what) {
        std::ostringstream os;
        os << Now() << " n" << node << " " << what;
        m_run.trace.push_back(os.str());
    }
    void AntTx(std::string node, uint8_t type, bool broadcast) {
        ++m_run.antTx[{Index(node), type}];
        m_run.firstAntTx.try_emplace({Index(node), type}, Now());
        Log(node, "tx ant " + std::to_string(type) + (broadcast ? " bcast" : " ucast"));
        if (!m_repairAgainEarly) MaybeRepairAgain(Index(node), type);
        MaybeCrash(Index(node), type);
    }
    void MaybeRepairAgain(uint32_t node, uint8_t type) {
        if (!m_repairAgainArmed || node != m_repairAgain->first || type != kNotification) return;
        m_repairAgainArmed = false;
        InjectUnroutable(node, m_repairAgain->second);
    }
    void InjectUnroutable(uint32_t node, uint32_t away) {
        m_nodes.Get(away)->GetObject<MobilityModel>()->SetPosition(Vector(20000.0, 0.0, 0.0));
        auto at = [](uint32_t i) {
            return ToNodeAddress(Ipv4Address(Ipv4Address("10.1.0.1").Get() + i));
        };
        const auto dst = static_cast<uint32_t>(m_dstIndex);
        const ::hopnet::core::DataHeader h{.source = at(0),
                                           .destination = at(dst),
                                           .target = at(98),
                                           .travelled = 1,
                                           .route = {at(0), at(node), at(98), at(dst)}};
        Ptr<Packet> p = Create<Packet>(16);
        UdpHeader udp;
        udp.SetSourcePort(49153);
        udp.SetDestinationPort(kDataPort);
        p->AddHeader(udp);
        p = ns3::hopnet::AddDataHeader(p, 17, h);
        p->AddPacketTag(SwarmPrevHopTag(Ipv4Address("10.1.0.1")));
        Ipv4Header ip;
        ip.SetSource(Ipv4Address("10.1.0.1"));
        ip.SetDestination(m_dst);
        ip.SetProtocol(17);
        ip.SetTtl(64);
        Ptr<Node> n = m_nodes.Get(node);
        Proto(node)->RouteInput(p, ip, n->GetDevice(0), {}, {}, {}, {});
    }
    void ControlTx(std::string node, uint8_t kind, bool, uint32_t) {
        if (m_repairAgainEarly) MaybeRepairAgain(Index(node), kind);
        MaybeCrash(Index(node), kInControlTx);
    }
    void ControlRx(std::string node, uint8_t kind, uint32_t) {
        ++m_run.antRx[{Index(node), kind}];
        m_run.firstAntRx.try_emplace({Index(node), kind}, Now());
        Log(node, "rx ant " + std::to_string(kind));
        MaybeCrash(Index(node), kInControlRx - kind);
    }
    void AntOverheard(std::string node, uint8_t type) {
        if (type == static_cast<uint8_t>(AntType::ExternalForward))
            MaybeCrash(Index(node), kInOverheard);
    }
    void DataDecision(std::string node, Ipv4Address dest, swarm::core::RouteAction a) {
        const int action = static_cast<int>(a);
        ++m_run.decisions[{Index(node), action}];
        m_run.firstDecision.try_emplace({Index(node), action}, Now());
        std::ostringstream os;
        os << "data " << action << " to " << dest;
        Log(node, os.str());
        MaybeCrash(Index(node), kInDecision);
    }
    void StateSize(std::string node, uint32_t, uint32_t) { MaybeCrash(Index(node), kInStateSize); }
    void RouteChanged(std::string node, Ipv4Address dest, Ipv4Address, bool added) {
        if (Index(node) == m_src && dest == m_dst) m_run.srcRoutes.emplace_back(Now(), added);
        if (m_dataInResetArmed && !added && !m_crashArmed && Index(node) == m_crashIn->node) {
            m_dataInResetArmed = false;
            Log(node, "lost in the reset");
            if (*m_dataInReset) {
                Proto(Index(node))->Crash();
                Proto(Index(node))->Start();
            }
            InjectUnroutable(Index(node), 0);
        }
        MaybeCrash(Index(node), added ? kInRouteAdded : kInRouteLost);
    }
    void IpTx(std::string node, Ptr<const Packet> p, Ptr<Ipv4>, uint32_t interface) {
        if (Now() == m_run.crashedAt && Index(node) == m_crashIn->node) {
            Ipv4Header ip;  // ants and data are UDP; ns-3's ICMP for a dropped packet is not
            p->PeekHeader(ip);
            if (ip.GetProtocol() == 17) ++m_run.udpAtCrash;
        }
        for (char ch : node)
            m_run.txDigest = (m_run.txDigest ^ static_cast<uint8_t>(ch)) * 0x100000001b3ull;
        for (uint8_t b : Bytes(p))
            m_run.txDigest = (m_run.txDigest ^ b) * 0x100000001b3ull;
        // Only the flow's packets on the air: ants go to a neighbour, and
        // interface 0 is the loopback a node's own data takes first.
        Ipv4Header ip;
        p->PeekHeader(ip);
        if (ip.GetDestination() != m_dst || interface == 0) return;
        if (Index(node) == m_src) {
            Ptr<Packet> q = p->Copy();
            q->RemoveHeader(ip);
            if (const auto lead = ns3::hopnet::ReadDataHeader(q, ip.GetProtocol(), kCap))
                m_run.srcRoutesSent.emplace_back(Now(), lead->header.route);
        }
        if (++m_uids[{Index(node), p->GetUid()}] == 2) {
            ++m_run.resent[Index(node)];
            m_resentUids.insert(p->GetUid());
            Log(node, "resent data");
        }
    }
    void IpDrop(std::string node, const Ipv4Header&, Ptr<const Packet> p,
                Ipv4L3Protocol::DropReason reason, Ptr<Ipv4>, uint32_t) {
        if (reason != Ipv4L3Protocol::DROP_ROUTE_ERROR) return;
        ++m_run.routeErrorDrops[Index(node)];
        m_run.dropped.emplace_back(Now(), p->GetUid());
        Log(node, "drop data");
        MaybeCrash(Index(node), kInDrop);
    }
    void Send() { SendOn(m_srcSocket); }
    void SendOn(Ptr<Socket> socket) {
        ++m_run.sent;
        Ptr<Packet> p = Create<Packet>(64);
        m_run.sentUids.push_back(p->GetUid());
        socket->SendTo(p, 0, InetSocketAddress(m_dst, kDataPort));
    }
    void Receive(Ptr<Socket> s) {
        while (Ptr<Packet> p = s->Recv()) {
            ++m_run.received;
            m_run.receivedAt.push_back(Now());
            m_run.receivedUids.insert(p->GetUid());
            if (Simulator::Now() >= m_breakAt) ++m_run.receivedAfterBreak;
            if (m_resentUids.count(p->GetUid())) ++m_run.resentDelivered;
            Log(std::to_string(m_dstIndex), "rx data");
        }
    }

    std::vector<Vector> m_positions;
    std::vector<std::pair<std::string, Ptr<AttributeValue>>> m_attributes;
    uint32_t m_src = 0;
    int m_dstIndex = 0;
    double m_start = 0;
    double m_interval = 1;
    uint32_t m_packets = 0;
    std::vector<double> m_extra;
    std::vector<std::pair<double, uint32_t>> m_own;
    std::vector<Moved> m_moves;
    std::vector<Restarted> m_restarts;
    std::vector<Operated> m_lifecycle;
    std::optional<CrashedIn> m_crashIn;
    std::optional<uint32_t> m_downBeforeRun;
    bool m_crashArmed = false;
    bool m_dataAfterRestart = false;
    std::optional<bool> m_dataInReset;
    bool m_dataInResetArmed = false;
    std::optional<std::pair<uint32_t, uint32_t>> m_repairAgain;  ///< (node, away)
    bool m_repairAgainEarly = false;
    bool m_repairAgainArmed = false;
    std::vector<std::pair<double, uint32_t>> m_checkpoints;

    FieldRun m_run;
    NodeContainer m_nodes;
    Ptr<Socket> m_srcSocket;
    Ipv4Address m_dst;
    Time m_breakAt;
    std::map<std::pair<uint32_t, uint64_t>, uint32_t> m_uids;
    std::set<uint64_t> m_resentUids;
};

/// Runs `field` twice with `seed`: the same trace and the same IPv4 `Tx`
/// bytes both times (org rule 5); returns the first run.
#define HOPNET_RUN_TWICE(field, seed, stop, out)                                                   \
    do {                                                                                           \
        out = (field).Run(seed, stop);                                                             \
        const FieldRun again_ = (field).Run(seed, stop);                                           \
        NS_TEST_ASSERT_MSG_GT(out.trace.size(), 0u, "something happened");                         \
        NS_TEST_EXPECT_MSG_EQ((out.trace == again_.trace), true, "same seed twice: same trace");   \
        NS_TEST_EXPECT_MSG_EQ(out.txDigest, again_.txDigest, "same seed twice: same IP output");   \
    } while (false)

/// #5 (e), fidelity "How a broken link is detected": a data packet the MAC
/// returns at a relay takes another neighbour with pheromone toward its
/// target. Node 1 relays an intra-zone flow 0 -> 2 and reaches node 2 directly
/// and through node 3. Node 2 starts out of node 1's range, so node 1 learns
/// it through node 3 first (with both links up, node 3's re-broadcast of node
/// 2's internal ant leaves at the instant node 1's does, and node 1 never hears
/// it); at 6 s node 2 comes within range, at 8 s it leaves again, while data
/// flows.
class RerouteTestCase : public TestCase {
public:
    RerouteTestCase()
        : TestCase("failure: a packet the MAC returns at a relay takes the other neighbour") {}

private:
    void DoRun() override {
        Field f({{0, 0, 0}, {200, 0, 0}, {450, 100, 0}, {300, 150, 0}});
        f.Flow(0, 2, 6.5, 0.1, 30)
            .Move(6.0, 2, Vector(400, 0, 0))
            .Move(8.0, 2, Vector(450, 100, 0));
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, 10.0, r);
        NS_TEST_ASSERT_MSG_EQ(r.sent, 30u, "packets sent");
        // OnDataUndelivered -> onDataSendFailure -> ResendData through node 3.
        NS_TEST_EXPECT_MSG_GT(r.resent[1], 0u, "node 1 resends a packet the MAC gave back");
        NS_TEST_EXPECT_MSG_GT(r.resentDelivered, 0u, "a resent packet reaches node 2");
        NS_TEST_EXPECT_MSG_EQ(r.received, r.sent, "every packet delivered");
        NS_TEST_EXPECT_MSG_GT(r.receivedAfterBreak, 0u, "delivered after the link broke");
        // Another neighbour had pheromone: no drop, no hold, no repair.
        NS_TEST_EXPECT_MSG_EQ(r.routeErrorDrops[1], 0u, "node 1 drops nothing");
        NS_TEST_EXPECT_MSG_EQ(r.maxWaiting[1], 0u, "node 1 holds nothing");
        NS_TEST_EXPECT_MSG_EQ(Count(r.decisions, 1, kQueue), 0u, "no local repair at node 1");
    }
};

/// The chain 0-1-2-3-4 (the flow 0 -> 4 is inter-zone: Path <0, 2, 4>) with
/// a detour below it from node 1: 5 (200,-240), 6 (400,-360), and, when
/// `reachable`, 7 (600,-240), a neighbour of node 3. At 6 s node 2 leaves:
/// node 1, a transit relay toward Path node 2 with no other neighbour toward
/// it, starts a local repair (#5 (i), (m)).
Field RepairField(bool reachable) {
    std::vector<Vector> p = {{0, 0, 0},   {200, 0, 0},    {400, 0, 0},   {600, 0, 0},
                             {800, 0, 0}, {200, -240, 0}, {400, -360, 0}};
    if (reachable) p.emplace_back(600, -240, 0);
    Field f(p);
    f.Flow(0, 4, 3.0, 0.2, 40).Break(6.0, 2).Sample(5.9, 0).Sample(6.5, 1);
    return f;
}

/// §4.3 and #5 (i)-(k), (m): the repair ant finds node 4 through the detour;
/// the packet the MAC gave back waits at node 1 and goes on the repaired
/// route, and the notification ant makes the source replace its record.
class RepairSucceedsTestCase : public TestCase {
public:
    RepairSucceedsTestCase()
        : TestCase("failure: a local repair at a transit relay succeeds, the source is notified") {}

private:
    void DoRun() override {
        Field f = RepairField(true);
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, 12.0, r);
        NS_TEST_ASSERT_MSG_EQ(r.sent, 40u, "packets sent");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{5.9, 0}].interRt), 1u,
                              "node 0's record before the break");
        // The failed packet is held (Hold) while the repair ant searches.
        NS_TEST_EXPECT_MSG_GT(Count(r.decisions, 1, kQueue), 0u, "node 1 queues the packet");
        NS_TEST_EXPECT_MSG_GT(r.maxWaiting[1], 0u, "node 1 holds it");
        NS_TEST_EXPECT_MSG_GT(Count(r.antTx, 1, kExternal), 0u, "node 1 sends a repair ant");
        // The backward ant: Resume -> resume() -> SendData -> ResendData.
        NS_TEST_EXPECT_MSG_GT(r.resent[1], 0u, "node 1 resends the held packet");
        NS_TEST_EXPECT_MSG_GT(r.resentDelivered, 0u, "it reaches node 4 on the repaired route");
        NS_TEST_EXPECT_MSG_EQ(r.received, r.sent, "every packet delivered");
        NS_TEST_EXPECT_MSG_GT(r.receivedAfterBreak, 0u, "delivered after the link broke");
        // (j), (k): the notification ant reaches the source, which replaces
        // its record (removed and added at that instant).
        NS_TEST_EXPECT_MSG_GT(Count(r.antTx, 1, kNotification), 0u, "a notification ant");
        NS_TEST_ASSERT_MSG_EQ((r.firstAntRx.count({0, kNotification})), 1u, "it reaches node 0");
        const int64_t notified = r.firstAntRx.at({0, kNotification});
        uint32_t removed = 0;
        uint32_t added = 0;
        for (const auto& [t, add] : r.srcRoutes)
            if (t == notified) ++(add ? added : removed);
        NS_TEST_EXPECT_MSG_EQ(removed, 1u, "node 0 removes its record on the notification");
        NS_TEST_EXPECT_MSG_EQ(added, 1u, "and stores the spliced route");
        // The route node 0 puts on its next packet: the spliced one, <0, 1, ...,
        // 4> without node 2, read before node 1 could rewrite it.
        auto at = [](uint32_t i) { return Ipv4Address("10.1.0.1").Get() + i; };
        const std::vector<swarm::core::NodeAddress>* before = nullptr;
        const std::vector<swarm::core::NodeAddress>* after = nullptr;
        for (const auto& [t, route] : r.srcRoutesSent) {
            if (t < Seconds(6.0).GetNanoSeconds()) before = &route;  // before the break
            if (t > notified && !after) after = &route;
        }
        NS_TEST_ASSERT_MSG_EQ((before && after), true, "node 0 sends before and after");
        auto has = [&](const std::vector<swarm::core::NodeAddress>& v, uint32_t i) {
            return std::find(v.begin(), v.end(), at(i)) != v.end();
        };
        NS_TEST_EXPECT_MSG_EQ(has(*before, 2), true, "before: the route goes through node 2");
        NS_TEST_ASSERT_MSG_GT(after->size(), 2u, "after: a loose source route");
        NS_TEST_EXPECT_MSG_EQ(after->front(), at(0), "after: from node 0");
        NS_TEST_EXPECT_MSG_EQ(after->back(), at(4), "after: to node 4");
        NS_TEST_EXPECT_MSG_EQ(has(*after, 1), true, "after: through node 1, where it was spliced");
        NS_TEST_EXPECT_MSG_EQ(has(*after, 2), false, "after: not through node 2");
        NS_TEST_EXPECT_MSG_EQ(r.interRt[0], 1u, "node 0 keeps one record");
        NS_TEST_EXPECT_MSG_EQ(Count(r.antTx, 1, kError), 0u, "no error ant");
        NS_TEST_EXPECT_MSG_EQ(r.waiting[1], 0u, "nothing left waiting at node 1");
    }
};

/// §4.3 and #5 (l), (m): no way to node 4 (the detour ends at node 6). The
/// repair waits Config::repairTimeout (a transit relay has no delay estimate,
/// fidelity "Local-repair wait"), then the error ant tells the source, which
/// removes its record, and the held packets are dropped (DiscardPending).
class RepairFailsTestCase : public TestCase {
public:
    RepairFailsTestCase()
        : TestCase("failure: a local repair that finds nothing ends in an error ant and a drop") {}

private:
    void DoRun() override {
        // The second wait is no whole number of nanoseconds: its timer is
        // rounded down, so it fires before the wait in doubles is over (#362).
        for (const double wait : {::hopnet::core::Config{}.repairTimeout, 1.0000000004})
            Run(wait);
    }
    void Run(double repairTimeout) {
        Field f = RepairField(false);
        f.With("RepairTimeout", DoubleValue(repairTimeout));
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, 12.0, r);
        NS_TEST_ASSERT_MSG_EQ(r.sent, 40u, "packets sent");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{5.9, 0}].interRt), 1u,
                              "node 0's record before the break");
        NS_TEST_EXPECT_MSG_GT(Count(r.antTx, 1, kExternal), 0u, "node 1 sends a repair ant");
        NS_TEST_EXPECT_MSG_GT((r.samples[{6.5, 1}].waiting), 0u, "node 1 holds packets meanwhile");
        // The repair timer fires after the wait: DiscardPending, the error ant.
        NS_TEST_ASSERT_MSG_EQ((r.firstDecision.count({1, kQueue})), 1u, "the repair starts");
        NS_TEST_ASSERT_MSG_EQ((r.firstDecision.count({1, kDiscardPending})), 1u, "and is given up");
        const int64_t wait =
            r.firstDecision.at({1, kDiscardPending}) - r.firstDecision.at({1, kQueue});
        NS_TEST_EXPECT_MSG_EQ(wait, Seconds(repairTimeout).GetNanoSeconds(),
                              "after Config::repairTimeout");
        NS_TEST_ASSERT_MSG_EQ((r.firstAntTx.count({1, kError})), 1u, "node 1 sends an error ant");
        NS_TEST_EXPECT_MSG_EQ((r.firstAntTx.at({1, kError})),
                              (r.firstDecision.at({1, kDiscardPending})), "at the end of the wait");
        NS_TEST_EXPECT_MSG_EQ(Count(r.antTx, 1, kNotification), 0u, "no notification ant");
        // Discard: what node 1 held is dropped through the error callback.
        NS_TEST_EXPECT_MSG_GT(r.routeErrorDrops[1], 0u, "node 1 drops what it held");
        NS_TEST_EXPECT_MSG_EQ(r.waiting[1], 0u, "nothing left waiting at node 1");
        // The source removes its record for node 4 when the error ant arrives.
        NS_TEST_ASSERT_MSG_EQ((r.firstAntRx.count({0, kError})), 1u,
                              "the error ant reaches node 0");
        bool removed = false;
        for (const auto& [t, add] : r.srcRoutes)
            removed = removed || (!add && t == r.firstAntRx.at({0, kError}));
        NS_TEST_EXPECT_MSG_EQ(removed, true, "node 0 removes its record on the error ant");
        NS_TEST_EXPECT_MSG_EQ(r.interRt[0], 0u, "and holds none at the end");
        NS_TEST_EXPECT_MSG_EQ(r.receivedAfterBreak, 0u, "nothing reaches node 4 after the break");
    }
};

/// #86: a repair that ends cancels its own timer only. The notification ant it
/// sends starts the next repair for the same destination from inside a trace;
/// nothing answers that one, so its timer must still end it.
class RepairAgainInsideTraceTestCase : public TestCase {
public:
    RepairAgainInsideTraceTestCase()
        : TestCase("failure: a repair started while another ends keeps its timer") {}

private:
    void DoRun() override {
        for (const bool early : {true, false})
            Run(early);
    }
    void Run(bool early) {
        Field f = RepairField(true);
        f.Flow(0, 4, 3.0, 0.2, 16).RepairAgainInNotification(1, 7, early);  // the last at 6.0 s
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, 9.0, r);
        const auto ended = r.firstAntTx.find({1, kNotification});
        const auto gaveUp = r.firstDecision.find({1, kDiscardPending});
        NS_TEST_ASSERT_MSG_EQ((ended != r.firstAntTx.end()), true, "a repair succeeds");
        NS_TEST_ASSERT_MSG_EQ((gaveUp != r.firstDecision.end()), true, "the next one ends");
        // The runner goes on after a failed ASSERT.
        if (ended == r.firstAntTx.end() || gaveUp == r.firstDecision.end()) return;
        NS_TEST_EXPECT_MSG_EQ(gaveUp->second - ended->second,
                              Seconds(::hopnet::core::Config{}.repairTimeout).GetNanoSeconds(),
                              "at its wait");
        NS_TEST_EXPECT_MSG_EQ(r.waiting[1], 0u, "nothing left waiting at node 1");
    }
};

/// #386: a failed repair at node 1 drops the packets it held for node 0 and
/// keeps node 1's own, which waits for node 1's discovery. The detour (node 7)
/// appears later, and node 1's next discovery delivers both of its packets.
class RepairFailsKeepsOwnTestCase : public TestCase {
public:
    RepairFailsKeepsOwnTestCase()
        : TestCase("failure: a failed local repair keeps the node's own packets") {}

private:
    void DoRun() override {
        Field f = RepairField(true);
        f.With("RepairBufferTimeout", DoubleValue(10.0))
            .Flow(0, 4, 3.0, 0.2, 17)  // the last at 6.2 s
            .Move(0.0, 7, Vector(20000.0, 0.0, 0.0))
            .Move(8.0, 7, Vector(600.0, -240.0, 0.0))
            .SendFrom(6.5, 1)
            .SendFrom(12.5, 1)
            .Sample(6.9, 1)
            .Sample(7.9, 1);
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, 15.0, r);
        NS_TEST_ASSERT_MSG_EQ(r.sentUids.size(), 19u, "packets sent");
        NS_TEST_ASSERT_MSG_EQ((r.firstDecision.count({1, kDiscardPending})), 1u, "the repair ends");
        NS_TEST_EXPECT_MSG_GT((r.samples[{6.9, 1}].waiting), 1u,
                              "node 1 holds its own packet and node 0's");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{7.9, 1}].waiting), 1u, "then only its own");
        NS_TEST_EXPECT_MSG_GT(r.routeErrorDrops[1], 0u, "node 0's are dropped");
        for (const std::size_t own : {17u, 18u})
            NS_TEST_EXPECT_MSG_EQ(r.receivedUids.count(r.sentUids[own]), 1u,
                                  "node 1's own packets arrive");
        NS_TEST_EXPECT_MSG_EQ(r.waiting[1], 0u, "nothing left waiting at node 1");
    }
};

/// Org rule 7, fidelity "Local-repair buffer": a source with no route to an
/// address no node has holds at most RepairBufferCapacity packets, the oldest
/// dropped through the error callback, none before RepairBufferTimeout, and
/// none once it is over. A probe packet's Hold, while the held ones are past
/// half the timeout, is the purge opportunity that must expire nothing.
/// When "over" is (#305): PurgeHeldOnExpiry on (the default), at the packet's
/// own expiry; off, at the next Hold, Resume or internal-ant tick, so the bound
/// is RepairBufferTimeout + InternalAntPeriod.
class HeldQueueBoundsTestCase : public TestCase {
public:
    HeldQueueBoundsTestCase()
        : TestCase("failure: the held queue keeps RepairBufferCapacity and RepairBufferTimeout") {}

private:
    void DoRun() override {
        for (const bool onExpiry : {false, true})
            Run(onExpiry);
    }
    void Run(bool onExpiry) {
        constexpr uint32_t kCapacity = 4;
        constexpr double kTimeout = 1.0;
        constexpr double kLast = 3.0 + 0.01 * 9;  // the tenth packet
        constexpr double kProbe = kLast + 0.8;    // the held ones 0.80-0.83 s old
        const double over = kProbe + kTimeout + ::hopnet::core::Config{}.internalAntPeriod;
        const double lastExpired = kLast + kTimeout + 0.01;  // all but the probe expired
        const double expired = kProbe + kTimeout + 0.01;     // every held packet expired
        Field f({{0, 0, 0}, {200, 0, 0}, {400, 0, 0}});
        f.With("RepairBufferCapacity", UintegerValue(kCapacity))
            .With("RepairBufferTimeout", DoubleValue(kTimeout))
            .With("PurgeHeldOnExpiry", BooleanValue(onExpiry))
            .Flow(0, -1, 3.0, 0.01, 10)
            .SendAt(kProbe)
            .Sample(3.5, 0)
            .Sample(kProbe + 0.01, 0)
            .Sample(lastExpired, 0)
            .Sample(expired, 0)
            .Sample(over, 0);
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, over + 1.0, r);
        NS_TEST_ASSERT_MSG_EQ(r.sent, 11u, "packets sent");
        NS_TEST_ASSERT_MSG_EQ(r.sentUids.size(), 11u, "their uids");
        NS_TEST_EXPECT_MSG_GT(Count(r.decisions, 0, kQueue), 0u, "node 0 queues them");
        NS_TEST_EXPECT_MSG_EQ(r.maxWaiting[0], kCapacity, "never more than the capacity");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{3.5, 0}].waiting), kCapacity, "full");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{3.5, 0}].drops), 10u - kCapacity, "six dropped");
        // Which: the six oldest, in the order sent, not the newest refused.
        NS_TEST_ASSERT_MSG_EQ(r.dropped.size(), 11u, "every packet dropped in the end");
        for (uint32_t k = 0; k < 10u - kCapacity; ++k)
            NS_TEST_EXPECT_MSG_EQ(r.dropped[k].second, r.sentUids[k], "the oldest go first");
        // The probe evicts the oldest held packet, and nothing expires early.
        NS_TEST_EXPECT_MSG_EQ((r.samples[{kProbe + 0.01, 0}].waiting), kCapacity,
                              "full after the probe: nothing expired before the timeout");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{kProbe + 0.01, 0}].drops), 11u - kCapacity,
                              "only the oldest evicted");
        NS_TEST_EXPECT_MSG_EQ(r.dropped[10u - kCapacity].second, r.sentUids[10u - kCapacity],
                              "the seventh packet is the one evicted");
        if (onExpiry) {  // each at its own expiry
            NS_TEST_EXPECT_MSG_EQ((r.samples[{lastExpired, 0}].waiting), 1u,
                                  "on: only the probe left once the others expired");
            NS_TEST_EXPECT_MSG_EQ((r.samples[{expired, 0}].waiting), 0u,
                                  "on: none once the probe expired");
            for (uint32_t k = 10u - kCapacity + 1; k < 11u; ++k) {
                const double sentAt = k < 10u ? 3.0 + 0.01 * k : kProbe;
                const int64_t late =
                    r.dropped[k].first - Seconds(sentAt + kTimeout).GetNanoSeconds();
                NS_TEST_EXPECT_MSG_EQ(r.dropped[k].second, r.sentUids[k], "in the order sent");
                NS_TEST_EXPECT_MSG_EQ((late >= 0 && late <= 1000), true,
                                      "on: dropped within 1 us of its timeout");
            }
        } else {  // at the next purge opportunity: node 0's internal-ant tick
            NS_TEST_EXPECT_MSG_EQ((r.samples[{expired, 0}].waiting), kCapacity,
                                  "off: still held just after the timeout (the bound is "
                                  "RepairBufferTimeout + InternalAntPeriod)");
        }
        NS_TEST_EXPECT_MSG_EQ((r.samples[{over, 0}].waiting), 0u, "none after the timeout");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{over, 0}].drops), 11u, "every packet dropped");
        NS_TEST_EXPECT_MSG_EQ(r.received, 0u, "nothing delivered");
    }
};

/// #305, PurgeHeldOnExpiry across a restart: node 0 holds a packet from 3.0 s
/// (its expiry timer set for 4.0 s), shuts down at 3.2 s, which drops the
/// packet (#88) and cancels every timer, and starts at 3.3 s, then holds
/// another at 3.5 s, which goes at its own expiry.
class HeldPurgeRestartTestCase : public TestCase {
public:
    HeldPurgeRestartTestCase()
        : TestCase("failure: a shutdown drops what is held, and PurgeHeldOnExpiry's timer "
                   "works after the restart (#305, #88)") {}

private:
    void DoRun() override {
        Field f({{0, 0, 0}, {200, 0, 0}, {400, 0, 0}});
        f.With("RepairBufferTimeout", DoubleValue(1.0))
            .With("PurgeHeldOnExpiry", BooleanValue(true))
            .Flow(0, -1, 3.0, 0.5, 2)
            .Restart(3.2, 3.3, 0)
            .Sample(3.6, 0)
            .Sample(4.01, 0)
            .Sample(4.51, 0);
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, 5.0, r);
        NS_TEST_ASSERT_MSG_EQ(r.sent, 2u, "packets sent");
        NS_TEST_ASSERT_MSG_EQ(r.dropped.size(), 2u, "both dropped");
        NS_TEST_EXPECT_MSG_EQ(r.dropped[0].first, Seconds(3.2).GetNanoSeconds(),
                              "the first with the shutdown");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{3.6, 0}].waiting), 1u,
                              "the second, sent after the restart, is held");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{4.01, 0}].waiting), 1u, "for its whole timeout");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{4.51, 0}].waiting), 0u, "and goes at its own expiry");
    }
};

/// #88: the chain 0-1-2-3-4 at zone radius 2, a flow 0 -> 4 (between zones),
/// and node 2, the only relay between the halves, down from 10 s to 16 s, by a
/// crash and by a shutdown. It forgets every route at once, sends nothing while
/// down, learns the zones again after the start, and the flow recovers.
class RelayRestartTestCase : public TestCase {
public:
    RelayRestartTestCase()
        : TestCase("lifecycle: a relay down and up again keeps no route; delivery recovers (#88)") {
    }

private:
    void DoRun() override {
        for (const SwarmLifecycleOp down : {SwarmLifecycleOp::Crash, SwarmLifecycleOp::Shutdown}) {
            Field f({{0, 0, 0}, {200, 0, 0}, {400, 0, 0}, {600, 0, 0}, {800, 0, 0}});
            f.Flow(0, 4, 5.0, 0.1, 230)
                .Lifecycle(10.0, 2, down)
                .Lifecycle(16.0, 2, SwarmLifecycleOp::Start)
                .Sample(9.99, 2)
                .Sample(10.001, 2)
                .Sample(15.99, 2)
                .Sample(16.0, 2)
                .Sample(28.0, 2);
            FieldRun r;
            HOPNET_RUN_TWICE(f, 1, 29.0, r);
            const auto in = [&r](double from, double to) {
                return std::count_if(r.receivedAt.begin(), r.receivedAt.end(), [&](int64_t t) {
                    return t >= Seconds(from).GetNanoSeconds() && t < Seconds(to).GetNanoSeconds();
                });
            };
            NS_TEST_EXPECT_MSG_GT(in(5.0, 10.0), 0, "delivered before");
            NS_TEST_EXPECT_MSG_EQ(in(10.1, 16.0), 0, "nothing while the only relay is down");
            NS_TEST_EXPECT_MSG_GT(in(20.0, 29.0), 0, "delivered again after the restart");
            NS_TEST_EXPECT_MSG_GT((r.samples[{9.99, 2}].cells), 0u, "node 2 has routes");
            for (const double t : {10.001, 15.99, 16.0}) {
                const Checkpoint& s = r.samples[{t, 2}];
                NS_TEST_EXPECT_MSG_EQ(s.cells, 0u, "no IntraRT cell at " << t);
                NS_TEST_EXPECT_MSG_EQ(s.interRt, 0u, "no InterRT record at " << t);
                NS_TEST_EXPECT_MSG_EQ(s.waiting, 0u, "nothing held at " << t);
            }
            NS_TEST_EXPECT_MSG_GT((r.samples[{28.0, 2}].cells), 0u, "and learns them again");
            for (const std::string& line : r.trace) {
                const int64_t t = std::stoll(line);
                if (t > Seconds(10.0).GetNanoSeconds() && t < Seconds(16.0).GetNanoSeconds()) {
                    NS_TEST_EXPECT_MSG_EQ((line.find(" n2 ") == std::string::npos), true,
                                          "node 2 is silent while down: " << line);
                }
            }
        }
    }
};

/// #88: a trace callback takes the node down in the middle of its internal-ant
/// tick, and starts it at once or later. One chain of ticks goes on: after the
/// restart the node's ants are exactly a period apart.
class CrashInsideTickTestCase : public TestCase {
public:
    CrashInsideTickTestCase()
        : TestCase("lifecycle: a crash inside an internal-ant tick leaves one chain (#88)") {}

private:
    void DoRun() override {
        for (const double down : {0.0, 0.5}) {
            Field f({{0, 0, 0}});  // alone, so every ant is its own
            f.Flow(0, -1, 1.0, 1.0, 1).CrashInAntTx(4.0, 0, AntType::InternalForward, down);
            FieldRun r;
            HOPNET_RUN_TWICE(f, 1, 20.0, r);
            std::vector<int64_t> at;  // the internal ants of node 0, from the crash on
            for (const std::string& line : r.trace) {
                const int64_t t = std::stoll(line);
                if (line.find(" n0 tx ant 0") != std::string::npos &&
                    t >= Seconds(4.0).GetNanoSeconds())
                    at.push_back(t);
            }
            NS_TEST_ASSERT_MSG_GT(at.size(), 6u, "ants after the restart");
            for (std::size_t i = 2; i < at.size(); ++i)  // at[0]: the crash; at[1]: the start's
                NS_TEST_EXPECT_MSG_EQ(at[i] - at[i - 1], Seconds(2.0).GetNanoSeconds(),
                                      "one chain, down " << down << " s, ant " << i);
        }
    }
};

/// #88: a node shut down before the simulation runs sends nothing until it is
/// started, then one chain of internal ants.
class DownBeforeRunTestCase : public TestCase {
public:
    DownBeforeRunTestCase()
        : TestCase("lifecycle: a node down before the run starts one chain of ticks (#88)") {}

private:
    void DoRun() override {
        Field f({{0, 0, 0}});  // alone, so every ant is its own
        f.Flow(0, -1, 1.0, 1.0, 1).ShutdownBeforeRun(0).Lifecycle(5.0, 0, SwarmLifecycleOp::Start);
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, 20.0, r);
        std::vector<int64_t> at;
        for (const std::string& line : r.trace)
            if (line.find(" n0 tx ant 0") != std::string::npos) at.push_back(std::stoll(line));
        NS_TEST_ASSERT_MSG_GT(at.size(), 5u, "ants after the start");
        NS_TEST_EXPECT_MSG_EQ((at[0] >= Seconds(5.0).GetNanoSeconds()), true, "none before it");
        for (std::size_t i = 1; i < at.size(); ++i)
            NS_TEST_EXPECT_MSG_EQ(at[i] - at[i - 1], Seconds(2.0).GetNanoSeconds(),
                                  "one chain, ant " << i);
    }
};

/// #88: a callback takes the node down while the adapter works on its packets:
/// in the error callback of a dropped one (at its expiry, at the capacity, at
/// the end of a failed repair) or in the AntTx of the discovery a packet
/// started. Every packet is dropped once, and none stays held.
class CrashInsideCallbackTestCase : public TestCase {
public:
    CrashInsideCallbackTestCase()
        : TestCase("lifecycle: a crash inside a callback drops each packet once (#88)") {}

private:
    static constexpr uint32_t kAny = 0;
    void Check(Field f, double stop, uint32_t node, uint32_t packets, const std::string& what) {
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, stop, r);
        std::set<uint64_t> uids;
        for (const auto& [t, uid] : r.dropped)
            uids.insert(uid);
        NS_TEST_EXPECT_MSG_GT(r.routeErrorDrops[node], 0u, what << ": dropped");
        NS_TEST_EXPECT_MSG_EQ(uids.size(), r.dropped.size(), what << ": none reported twice");
        if (packets != kAny)
            NS_TEST_EXPECT_MSG_EQ(r.dropped.size(), packets, what << ": every packet reported");
        NS_TEST_EXPECT_MSG_EQ(r.waiting[node], 0u, what << ": none held");
    }
    void DoRun() override {
        const std::vector<Vector> chain{
            {0, 0, 0}, {200, 0, 0}, {400, 0, 0}, {600, 0, 0}, {800, 0, 0}};
        for (const bool onExpiry : {false, true}) {
            Field expiry(chain);
            expiry.With("RepairBufferTimeout", DoubleValue(1.0))
                .With("PurgeHeldOnExpiry", BooleanValue(onExpiry))
                .Flow(0, -1, 3.0, 0.01, 3)
                .CrashInDrop(0);
            Check(expiry, 9.0, 0, 3, onExpiry ? "expiry timer" : "expiry at the tick");
        }
        Field full(chain);
        full.With("RepairBufferCapacity", UintegerValue(4))
            .Flow(0, -1, 3.0, 0.01, 5)
            .CrashInDrop(0);
        Check(full, 5.0, 0, 5, "capacity");
        Field repair = RepairField(false);
        repair.CrashInDrop(1);
        Check(repair, 12.0, 1, kAny, "failed repair");
        Field discovery(chain);
        discovery.Flow(0, 4, 5.0, 0.1, 1).CrashInAntTx(5.0, 0, AntType::ExternalForward);
        Check(discovery, 9.0, 0, 1, "discovery");
        // The first decision is to send to node 2, which is in node 0's zone,
        // and to hold for node 4, which is not. For good, or started again.
        for (const double down : {-1.0, 0.0}) {
            Field decided(chain);
            decided.Flow(0, 2, 5.0, 0.1, 1).CrashInDataDecision(0, down);
            Check(decided, 9.0, 0, 1, "the decision to send");
            FieldRun r;
            HOPNET_RUN_TWICE(decided, 1, 9.0, r);
            NS_TEST_EXPECT_MSG_EQ(r.srcRoutesSent.size(), 0u, "a crashed node's data is not sent");
            NS_TEST_EXPECT_MSG_EQ(r.received, 0u, "and none arrives");
            Field queued(chain);
            queued.Flow(0, 4, 5.0, 0.1, 1).CrashInDataDecision(0, down).Sample(5.1, 0);
            Check(queued, 9.0, 0, 1, "the decision to hold");
            HOPNET_RUN_TWICE(queued, 1, 9.0, r);
            NS_TEST_EXPECT_MSG_EQ((r.samples[{5.1, 0}].waiting), 0u, "nothing held after it");
            NS_TEST_EXPECT_MSG_EQ((r.samples[{5.1, 0}].drops), 1u, "but dropped at once");
        }
    }
};

/// #88: what a node was doing when a trace callback crashed it is not finished
/// by the restarted node, nor added to the state it lost.
class NothingCarriedOverTestCase : public TestCase {
public:
    NothingCarriedOverTestCase()
        : TestCase("lifecycle: an ant in hand at a crash is neither sent nor remembered (#88)") {}

private:
    void DoRun() override {
        // Node 0 crashes and starts again inside the AntTx of an ant: node 1
        // hears nothing until node 0's next one.
        Field pair({{0, 0, 0}, {200, 0, 0}});
        pair.Flow(0, -1, 1.0, 1.0, 1).CrashInAntTx(4.0, 0, AntType::InternalForward, 0.0);
        FieldRun r;
        HOPNET_RUN_TWICE(pair, 1, 12.0, r);
        int sent = 0;       // node 0's ants from the crash on
        int heardOld = 0;   // node 1's receptions between the first two of them
        int heardNext = 0;  // and after the second
        for (const std::string& line : r.trace) {
            if (std::stoll(line) < Seconds(4.0).GetNanoSeconds()) continue;
            if (line.find(" n0 tx ant ") != std::string::npos) ++sent;
            if (line.find(" n1 rx ant ") != std::string::npos) ++(sent == 1 ? heardOld : heardNext);
        }
        NS_TEST_EXPECT_MSG_GT(sent, 1, "node 0 sends again after the restart");
        NS_TEST_EXPECT_MSG_EQ(heardOld, 0, "the ant from before the restart is not sent");
        NS_TEST_EXPECT_MSG_GT(heardNext, 0, "the next one is");

        // The same inside the core's own report of the ant, before AntTx. The
        // nodes are out of range, so each ant is of its node's own tick.
        Field apart({{0, 0, 0}, {5000, 0, 0}});
        apart.Flow(0, -1, 1.0, 1.0, 1);
        FieldRun plain;
        HOPNET_RUN_TWICE(apart, 1, 12.0, plain);
        apart.CrashInControlTx(4.0, 0);
        HOPNET_RUN_TWICE(apart, 1, 12.0, r);
        const auto antsFrom4 = [](const FieldRun& run) {
            std::vector<std::string> ants;
            for (const std::string& line : run.trace)
                if (std::stoll(line) >= Seconds(4.0).GetNanoSeconds() &&
                    line.find(" n0 tx ant ") != std::string::npos)
                    ants.push_back(line);
            return ants;
        };
        const auto before = antsFrom4(plain);
        const auto after = antsFrom4(r);
        NS_TEST_ASSERT_MSG_GT(before.size(), 1u, "node 0 sends ants after 4 s");
        NS_TEST_ASSERT_MSG_GT(after.size(), 1u, "and after the restart");
        NS_TEST_EXPECT_MSG_NE(after.front(), before.front(), "but not the one in hand");

        // Node 5, in range of nodes 0 and 1, overhears node 0's discovery.
        for (const bool crash : {false, true}) {
            Field f({{0, 0, 0}, {200, 0, 0}, {400, 0, 0}, {600, 0, 0}, {800, 0, 0}, {100, 100, 0}});
            f.Flow(0, 4, 5.0, 0.1, 1).Sample(6.9, 5);
            if (crash) f.CrashInAntOverheard(5);
            HOPNET_RUN_TWICE(f, 1, 7.0, r);
            if (crash)
                NS_TEST_EXPECT_MSG_EQ((r.samples[{6.9, 5}].queries), 0u, "forgotten by a crash");
            else
                NS_TEST_EXPECT_MSG_GT((r.samples[{6.9, 5}].queries), 0u, "remembered otherwise");
        }
    }
};

/// #378: a trace the core fires in the middle of a call takes the node down.
/// The rest of that call still runs on the core's tables: nothing it writes is
/// there afterwards, and nothing it walks is pulled away under it.
class CrashInsideReportTestCase : public TestCase {
public:
    CrashInsideReportTestCase()
        : TestCase("lifecycle: a crash inside a report of the core leaves no state (#378)") {}

private:
    void CheckCrash(const FieldRun& r, const std::string& what) {
        NS_TEST_ASSERT_MSG_EQ(r.cellsAfterCrash.has_value(), true, what << ": the crash happened");
        if (!r.cellsAfterCrash) return;  // the assertion returns only by default
        NS_TEST_EXPECT_MSG_EQ(*r.cellsAfterCrash, 0u, what << ": no cell right after it");
    }
    void Check(Field f, double stop, const std::string& what) {
        FieldRun r;
        HOPNET_RUN_TWICE(f.Sample(3.9, 1).Sample(stop - 0.01, 1), 1, stop, r);
        NS_TEST_EXPECT_MSG_GT((r.samples[{3.9, 1}].cells), 0u, what << ": cells before");
        CheckCrash(r, what);
        NS_TEST_EXPECT_MSG_EQ((r.samples[{stop - 0.01, 1}].cells), 0u, what << ": none after it");
    }
    /// `f` takes node 1 down; both others leave at 14 s, so that from then on
    /// every internal ant node 1 sends is its own.
    void CheckDown(Field f, bool restarted, const std::string& what) {
        FieldRun r;
        f.Break(14.0, 0).Break(14.0, 2);
        HOPNET_RUN_TWICE(f.Sample(3.9, 1).Sample(13.9, 1), 1, 23.0, r);
        CheckCrash(r, what);
        NS_TEST_EXPECT_MSG_EQ(r.udpAtCrash, 0u, what << ": the packet in hand is not sent");
        NS_TEST_EXPECT_MSG_GT((r.samples[{3.9, 1}].cells), 0u, what << ": cells before");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{13.9, 1}].cells > 0), restarted, what << ": cells after");
        int64_t down = std::numeric_limits<int64_t>::max();
        int64_t last = 0;
        int later = 0;    // what node 1 traces after the event that took it down
        int periods = 0;  // between its own internal ants, once alone
        for (const std::string& line : r.trace) {
            const int64_t t = std::stoll(line);
            if (line.find(" n1 crash") != std::string::npos) down = t;
            if (t <= down || line.find(" n1 ") == std::string::npos) continue;
            ++later;
            if (t < Seconds(14.1).GetNanoSeconds() || line.find(" tx ant 0") == std::string::npos)
                continue;
            if (last > 0) {
                ++periods;
                NS_TEST_EXPECT_MSG_EQ(t - last, Seconds(2.0).GetNanoSeconds(), what << ": a chain");
            }
            last = t;
        }
        NS_TEST_EXPECT_MSG_EQ((later > 0), restarted, what << ": heard of again");
        NS_TEST_EXPECT_MSG_EQ((periods >= 3), restarted, what << ": one chain of internal ants");
    }
    void CheckData(Field f, const std::string& what, bool inReset = false) {
        FieldRun r;
        HOPNET_RUN_TWICE(f.Sample(6.5, 1), 1, 6.6, r);
        CheckCrash(r, what);
        NS_TEST_EXPECT_MSG_EQ((r.samples[{6.5, 1}].waiting), 0u, what << ": not held");
        const auto lines = [&r](const std::string& text) {
            return std::count_if(r.trace.begin(), r.trace.end(), [&](const std::string& line) {
                return line.find(text) != std::string::npos;
            });
        };
        NS_TEST_EXPECT_MSG_EQ(lines(" n1 lost in the reset"), (inReset ? 1 : 0), what);
        NS_TEST_EXPECT_MSG_EQ(lines(" n1 data "), 0, what << ": not routed");
    }
    void DoRun() override {
        Field chain({{0, 0, 0}, {200, 0, 0}, {400, 0, 0}});
        chain.Flow(0, -1, 1.0, 1.0, 1);
        Field forward = chain;
        Check(forward.CrashInControlRx(4.0, 1, AntType::InternalForward), 9.0, "forward ant");
        Field backward = chain;
        Check(backward.CrashInControlRx(4.0, 1, AntType::Backward), 9.0, "backward ant");
        // Node 0 leaves: node 1 loses its cells in one walk of the table. Node
        // 2 comes near again: node 1 adds one.
        Field lost = chain;
        Check(lost.Break(4.0, 0).CrashInRouteChanged(4.0, 1, false), 14.0, "route lost");
        Field added = chain;
        added.Break(0.5, 2).Move(4.0, 2, Vector(400, 0, 0));
        Check(added.CrashInRouteChanged(4.0, 1, true), 9.0, "route added");
        // Started again inside the trace, the node learns its zone afresh.
        for (const bool rx : {false, true}) {
            Field again = chain;
            if (rx)
                again.CrashInControlRx(4.0, 1, AntType::InternalForward, 0.0);
            else
                again.Break(4.0, 0).CrashInRouteChanged(4.0, 1, false, 0.0);
            FieldRun r;
            HOPNET_RUN_TWICE(again.Sample(15.0, 1), 1, 15.1, r);
            CheckCrash(r, rx ? "restarted in ControlRx" : "restarted in RouteChanged");
            NS_TEST_EXPECT_MSG_GT((r.samples[{15.0, 1}].cells), 0u, "learned again");
        }
        // Each of the core's trace sources, both ways down, for good and
        // started again: nothing is left, nothing is sent while down, and one
        // chain of internal ants goes on after a restart.
        for (const std::string source :
             {"ControlTx", "ControlRx", "RouteChanged", "DataDecision", "StateSize"}) {
            for (const bool shutdown : {false, true}) {
                for (const double down : {-1.0, 0.0}) {
                    Field f = chain;
                    // These two need a table that changes: a lost neighbour.
                    if (source == "RouteChanged" || source == "StateSize") f.Break(4.0, 0);
                    f.Flow(0, 2, 4.0, 1.0, 12).DownInCoreTrace(4.0, 1, source, shutdown, down);
                    CheckDown(f, down == 0.0,
                              source + (shutdown ? ", shut down" : ", crashed") +
                                  (down == 0.0 ? " and started" : ""));
                }
            }
        }
        // A packet that arrives inside the trace after the restart, or inside
        // the reset's own report of a lost route, does not meet the tables from
        // before the crash: no decision, nothing held.
        Field base = chain;  // its flow starts after the run
        base.Flow(0, 2, 8.0, 1.0, 1).CrashInControlRx(4.0, 1, AntType::InternalForward, 0.0);
        Field after = base, reset = base, twice = base;
        CheckData(after.DataAfterRestart(), "data after the restart");
        CheckData(reset.DataInReset(false), "data in the reset", true);
        CheckData(twice.DataInReset(true), "a crash and data in the reset", true);
    }
};

/// #88: the protocol alone is shut down (its radio and interfaces stay up), so
/// frames still reach node 1 of the chain 0-1-2: it routes no data packet and
/// learns no route from them.
class DownNodeIgnoresFramesTestCase : public TestCase {
public:
    DownNodeIgnoresFramesTestCase()
        : TestCase("lifecycle: a protocol that is down takes no frame in (#88)") {}

private:
    void DoRun() override {
        Field f({{0, 0, 0}, {200, 0, 0}, {400, 0, 0}});
        f.Flow(0, 2, 5.0, 0.1, 40).Restart(6.0, 8.5, 1).Sample(8.49, 1);
        FieldRun r;
        HOPNET_RUN_TWICE(f, 1, 9.0, r);
        NS_TEST_EXPECT_MSG_GT(r.received, 0u, "node 1 relayed before");
        NS_TEST_EXPECT_MSG_EQ((r.samples[{8.49, 1}].cells), 0u, "no route learned while down");
        for (const std::string& line : r.trace) {
            const int64_t t = std::stoll(line);
            if (t > Seconds(6.0).GetNanoSeconds() && t < Seconds(8.5).GetNanoSeconds()) {
                NS_TEST_EXPECT_MSG_EQ((line.find(" n1 ") == std::string::npos), true,
                                      "node 1 decides nothing while down: " << line);
            }
        }
    }
};

/// #304: the chain 0-1-2-3, ZoneRadius 3, a flow 0 -> 3 (three hops, inside
/// the zone) from 10 ms, before any internal ant. Node 0 holds the packets
/// sent before an internal ant brings node 3 into its IntraRT (no peripheral
/// node at three hops yet, so no discovery and no InterRT route). (#304's
/// own five-node run has a diamond 1-{2, 3}-4, where #306's collisions keep
/// node 4 out of node 0's zone at 828d66c.)
class ResumeOnZoneRouteTestCase : public TestCase {
public:
    ResumeOnZoneRouteTestCase()
        : TestCase("failure: packets held until the IntraRT finds the destination (#304)") {}

private:
    void DoRun() override {
        // The resumed packets leave node 0 in one burst, its first unicast to
        // node 1: ns-3's ARP pending queue (3 packets by default) would drop
        // most of it before the radio. Raised for this case, restored after.
        TypeId::AttributeInformation info;
        NS_TEST_ASSERT_MSG_EQ(
            TypeId::LookupByName("ns3::ArpCache").LookupAttributeByName("PendingQueueSize", &info),
            true, "ArpCache::PendingQueueSize");
        struct Restore {
            Ptr<const AttributeValue> value;
            ~Restore() { Config::SetDefault("ns3::ArpCache::PendingQueueSize", *value); }
        } restore{info.initialValue};
        Config::SetDefault("ns3::ArpCache::PendingQueueSize", UintegerValue(64));
        for (const bool on : {false, true}) {
            Field f({{0, 0, 0}, {200, 0, 0}, {400, 0, 0}, {600, 0, 0}});
            f.With("ZoneRadius", UintegerValue(3))
                .With("ResumeOnZoneRoute", BooleanValue(on))
                .Flow(0, 3, 0.01, 0.1, 40);
            FieldRun r;
            HOPNET_RUN_TWICE(f, 1, 6.0, r);
            NS_TEST_ASSERT_MSG_EQ(r.sent, 40u, "packets sent");
            NS_TEST_EXPECT_MSG_GT(Count(r.decisions, 0, kQueue), 0u, "node 0 holds the first ones");
            NS_TEST_EXPECT_MSG_EQ(Count(r.antTx, 0, kExternal), 0u, "no discovery: no peripheral");
            NS_TEST_EXPECT_MSG_EQ(r.waiting[0], 0u, "nothing left waiting at node 0");
            if (!on) {  // the defect: every held packet waits out the timeout
                NS_TEST_EXPECT_MSG_EQ(r.routeErrorDrops[0], Count(r.decisions, 0, kQueue),
                                      "off: node 0 drops every packet it held");
                NS_TEST_EXPECT_MSG_EQ(r.received + r.routeErrorDrops[0], r.sent,
                                      "off: the rest reach node 3");
                continue;
            }
            NS_TEST_EXPECT_MSG_EQ(r.routeErrorDrops[0], 0u, "on: node 0 drops none of them");
            NS_TEST_EXPECT_MSG_EQ(r.received, r.sent, "on: every packet reaches node 3");
        }
    }
};

/// #306, fidelity "Flood jitter": a chain with a diamond, 0-1-2-{3, 4}-5-6,
/// radius 2. Node 0's only peripheral node is 2, and 2 reaches its peripheral
/// node 5 through 3 and through 4. Nodes 3 and 4 hear each internal ant of
/// node 2 (and of node 5) at one instant; re-broadcast at once, the two copies
/// collide at node 5 (at node 2), every period, so node 5 never enters node
/// 2's zone and the discovery dies at node 2 (FloodJitter 0, the default,
/// asserted as it is). With FloodJitter the copies part, and the discovery
/// from 0 reaches 6. With SkipRedundantBackward beside it the discovery still
/// does, on fewer ants.
class DiamondDiscoveryTestCase : public TestCase {
public:
    DiamondDiscoveryTestCase()
        : TestCase("discovery: a bordercaster reaching its peripheral node two ways (#306)") {}

private:
    void DoRun() override {
        const auto ants = [](const FieldRun& r, int kind) {
            uint64_t sum = 0;
            for (uint32_t i = 0; i < 7; ++i)
                sum += Count(r.antTx, i, kind);
            return sum;
        };
        const std::vector<std::pair<double, bool>> arms = {
            {0.0, false}, {0.01, false}, {0.1, false}, {0.1, true}};
        uint64_t answered = 0;  // backward ants with the jitter alone
        for (const auto& [jitter, skip] : arms) {
            Field f({{0, 0, 0},
                     {200, 0, 0},
                     {400, 0, 0},
                     {600, 100, 0},
                     {600, -100, 0},
                     {800, 0, 0},
                     {1000, 0, 0}});
            f.With("FloodJitter", DoubleValue(jitter))
                .With("SkipRedundantBackward", BooleanValue(skip))
                .Flow(0, 6, 3.0, 0.1, 70);
            FieldRun r;
            HOPNET_RUN_TWICE(f, 1, 11.0, r);
            NS_TEST_ASSERT_MSG_EQ(r.sent, 70u, "packets sent");
            NS_TEST_EXPECT_MSG_GT(Count(r.antRx, 2, kExternal), 0u,
                                  "node 2 receives the discovery");
            if (jitter == 0.0) {
                NS_TEST_EXPECT_MSG_EQ(Count(r.antTx, 2, kExternal), 0u,
                                      "no jitter: node 2 has no peripheral node to send to");
                NS_TEST_EXPECT_MSG_EQ(r.received, 0u, "no jitter: nothing delivered");
                continue;
            }
            NS_TEST_EXPECT_MSG_GT(Count(r.antTx, 2, kExternal), 0u, "node 2 bordercasts it");
            NS_TEST_EXPECT_MSG_GT(Count(r.antRx, 6, kExternal), 0u, "the discovery reaches node 6");
            NS_TEST_EXPECT_MSG_GT(Count(r.antRx, 0, kBackward), 0u, "node 6 answers node 0");
            NS_TEST_EXPECT_MSG_GT(r.received, 0u, "packets reach node 6");
            if (skip) {
                NS_TEST_EXPECT_MSG_LT(ants(r, kBackward), answered, "fewer backward ants");
            } else {
                answered = ants(r, kBackward);
            }
        }
    }
};

class HopnetTestSuite : public TestSuite {
public:
    HopnetTestSuite() : TestSuite("hopnet", Type::UNIT) {
        for (const auto& t : ::hopnet::core::test::AllTests()) {
            AddTestCase(new HopnetCoreTestCase(t), TestCase::Duration::QUICK);
        }
        AddTestCase(new WireTestCase, TestCase::Duration::QUICK);
        AddTestCase(new FuzzTestCase, TestCase::Duration::QUICK);
        AddTestCase(new ChainDeliveryTestCase, TestCase::Duration::QUICK);
        AddTestCase(new AttributeDefaultsTestCase, TestCase::Duration::QUICK);
        AddTestCase(new ZoneRadiusAttributeTestCase, TestCase::Duration::QUICK);
        AddTestCase(new DeterminismTestCase, TestCase::Duration::QUICK);
        AddTestCase(new ObserverTestCase, TestCase::Duration::QUICK);
        AddTestCase(new AdapterGuardsTestCase, TestCase::Duration::QUICK);
        AddTestCase(new InputGuardsTestCase, TestCase::Duration::QUICK);
        AddTestCase(new DeterministicMathTestCase, TestCase::Duration::QUICK);
        AddTestCase(new RerouteTestCase, TestCase::Duration::QUICK);
        AddTestCase(new RepairSucceedsTestCase, TestCase::Duration::QUICK);
        AddTestCase(new RepairFailsTestCase, TestCase::Duration::QUICK);
        AddTestCase(new RepairFailsKeepsOwnTestCase, TestCase::Duration::QUICK);
        AddTestCase(new RepairAgainInsideTraceTestCase, TestCase::Duration::QUICK);
        AddTestCase(new HeldQueueBoundsTestCase, TestCase::Duration::QUICK);
        AddTestCase(new HeldPurgeRestartTestCase, TestCase::Duration::QUICK);
        AddTestCase(new RelayRestartTestCase, TestCase::Duration::QUICK);
        AddTestCase(new CrashInsideTickTestCase, TestCase::Duration::QUICK);
        AddTestCase(new DownBeforeRunTestCase, TestCase::Duration::QUICK);
        AddTestCase(new CrashInsideCallbackTestCase, TestCase::Duration::QUICK);
        AddTestCase(new NothingCarriedOverTestCase, TestCase::Duration::QUICK);
        AddTestCase(new CrashInsideReportTestCase, TestCase::Duration::QUICK);
        AddTestCase(new DownNodeIgnoresFramesTestCase, TestCase::Duration::QUICK);
        AddTestCase(new ResumeOnZoneRouteTestCase, TestCase::Duration::QUICK);
        AddTestCase(new DiamondDiscoveryTestCase, TestCase::Duration::QUICK);
    }
};

HopnetTestSuite g_hopnetTestSuite;

}  // namespace
