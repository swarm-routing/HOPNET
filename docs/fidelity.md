# HOPNET: fidelity sheet

What the thesis specifies, what this implementation is to do, and where they
differ. Every row cites its source (`[KEY] §x`, `Fig. N`, `eq. N`, `p. N`), or
says `repo choice: <reason>`, or `unknown`. Checked by `swarm-routing/.github`
`tools/fidelity/fidelity.py check`.

`core/` is being written in slices (#5): the intra-zone half
(`core/hopnet-intrazone.{h,cc}`: the internal ants, eqs. 4.1–4.3, neighbour
discovery and loss, selection inside the zone), then the inter-zone half
(`core/hopnet-interzone.{h,cc}`, `hopnet-interzone-table`, `hopnet-data`:
bordercasting and its query control, the destination's generation check, the
external backward ant, the InterRT, data inside and between zones), then
§4.3's local repair (`core/hopnet-repair.cc`: the repair ant, the buffer and
the wait, notification and error ants), then the ns-3 module (`ns3/`, contrib
module `hopnet`), which carries the core's decisions out on swarm-core's
`SwarmRoutingBase`; its two plumbing choices are the Parameters rows "First internal ant" and
"Control port". The **Implementation** column
records what the fresh implementation does or is to do, and **Status** says
how it stands against the thesis. Section, equation and figure numbers are the thesis's; **page numbers
for [W07] are the thesis's printed page numbers** (the PDF page is the printed
page + 8). The thesis PDF is a scan with an OCR layer; every value below was
read from the page image, not only from the OCR text.

## Sources

<!-- fidelity:sources:begin -->
| Key | Citation | Link |
|---|---|---|
| DDG04 | Di Caro, Ducatelle & Gambardella, *AntHocNet: An Ant-Based Hybrid Routing Algorithm for Mobile Ad Hoc Networks*, Parallel Problem Solving from Nature - PPSN VIII, 2004, pp. 461–470 | <https://doi.org/10.1007/978-3-540-30217-9_47> |
| DDG05 | Di Caro, Ducatelle & Gambardella, *AntHocNet: an adaptive nature‐inspired algorithm for routing in mobile ad hoc networks*, European Transactions on Telecommunications 16(5), 2005, pp. 443–455 | <https://doi.org/10.1002/ett.1062> |
| SwarmCore | Joppi, *ns3-swarm-core*, Zenodo, 2026 | <https://doi.org/10.5281/zenodo.24138628> |
| W07 | Wang, *HOPNET: a Hybrid ant colony OPtimization routing algorithm for mobile ad hoc NETwork*, Master's thesis, University of Manitoba, 2008 | <https://hdl.handle.net/1993/20935> |
| W09 | Wang et al., *HOPNET: A hybrid ant colony optimization routing algorithm for mobile ad hoc network*, Ad Hoc Networks 7(4), 2009, pp. 690–705 | <https://doi.org/10.1016/j.adhoc.2008.06.001> |
<!-- fidelity:sources:end -->

The entries live in [`references.bib`](references.bib); the table is
generated from it (`fidelity.py bib sources`). [W07] is the primary source,
the only HOPNET text read in full; its title page is dated December 2007, and
the University of Manitoba's record gives 2008. [W09] is the journal version;
it was read in part on 2026-11-24 (prose and appendix pseudocode, not its
equations; *Which version*); rows cite it only for what it also leaves
unstated, and its differences from [W07] are notes (*Which version*, review of
2026-11-28) (Crossref and Semantic Scholar date
it 2009, OpenAlex 2008, the online-first year). [DDG04] is AntHocNet's
reference paper and the source of the AntHocNet experiments [W07] §5.4
compares against (see *The comparison the thesis ran*). [DDG05] is the paper
[W07] cites as its AntHocNet reference ([W07]'s bibliography entry [5] gives
the issue as 16(2)); it was read as its preprint, IDSIA Technical Report
IDSIA-27-04-2004, and the locators below are the preprint's.

## Which version of HOPNET

Two texts describe HOPNET:

- **The thesis**, [W07] ch. 4 (the algorithm) and ch. 5 (the evaluation in
  GloMoSim against AODV, AntHocNet and ZRP). This sheet is written from it;
  every row is the thesis's unless it says otherwise.
- **The journal paper**, [W09] (2009, four authors). It is the published,
  peer-reviewed version and may state what the thesis leaves out (the
  next-hop selection rule, timer values, ε). It was read in part on
  2026-11-24: its prose and appendix pseudocode, not its equations
  ([#21](https://github.com/swarm-routing/HOPNET/issues/21#issuecomment-7143286211)).
  It gives the next-hop rule's shape (ants explore unvisited neighbours
  first, then choose by pheromone; data inside a zone takes the
  highest-pheromone neighbour), and it disagrees with the repo choices on
  external-ant pheromone and on hello messages. The rows below still
  describe what `core/` implements; any row [W09] settles gets a `[W09]`
  source, and any place where it disagrees with [W07] needs a stated choice
  of version, pre-registered in an issue (#21).

**Review against both papers, 2026-11-28**
([#267](https://github.com/swarm-routing/HOPNET/issues/267)). The maintainer
reviewed every row against [W07] and the one [W09] copy held, a print whose
equations are blank: 79 rows confirmed, 1 corrected (Parameters, *AODV base
scenario: nodes, area*), 5 still unknown (the zone radius of the AODV
comparisons, the evaporation rate of the figures, runs per point and
confidence intervals, the AntHocNet set-up, each now saying that the held
[W09] copy is silent too, which a full copy may not be; and the [SwarmCore] source, which is software, not a paper).

- **Rows that hold for [W07], where [W09] says something different or
  more.** Their values are unchanged, pending a full copy of [W09] (#21).
  The rows: in Mechanisms, neighbour discovery, the stale IntraRT entry, the
  next-hop selection rule, route discovery between zones, the destination's
  sequence check, external backward ants and link-break detection; in
  Parameters, the internal forward ant period and the route-discovery retry
  policy. The topics on which [W09] differs: hello replies, removing an entry
  whose pheromone reaches zero, forwarding data to the highest-pheromone
  neighbour, a MAC link-failure trigger, InterRT updates by external ants,
  and a retry timer for backward ants.
- **Where the sources disagree.** [W09] and [W07] disagree in three places:
  the peripheral-node test is reversed; neighbours are found by hello replies
  in [W09] and by internal ants in [W07]; and the destination's
  sequence-number check uses the IntraRT in [W09] and the InterRT in [W07].
  The sheet follows [W07], as the accepted pre-registration on
  [#5](https://github.com/swarm-routing/HOPNET/issues/5) does.

There is no AntHocNet arm to compare with: HOPNET was never implemented in
AntHocNet (CONTEXT.md), so there is no *Differences from* section.

## Mechanisms

| Mechanism | Source | Implementation | Status |
|---|---|---|---|
| Zones: a node's routing zone is itself and every node within the zone radius, measured in hops; zones overlap and can differ in size | [W07] p. 23 | Zone membership from the hop counts the intra-zone ants record | as written |
| Peripheral (boundary) nodes are exactly the radius away; interior nodes are closer; all others are exterior | [W07] p. 23, p. 24, Fig. 4.1 | Peripheral iff the **minimum** IntraRT `hops` over the column equals the radius (a cell via a longer path does not make an interior node peripheral) | as written; "minimum over the column" is a repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)) |
| Two routing tables per node: a proactive Intrazone Routing Table (IntraRT) and an on-demand Interzone Routing Table (InterRT) | [W07] §4.1 | Two tables in `core/`; the pheromone one may be `swarm-core`'s `PheromoneTable` if it fits | as written |
| IntraRT: rows are the node's one-hop neighbours, columns the nodes of its zone; each cell holds ⟨pheromone, times visited, hops, SeqNo⟩ | [W07] p. 25 | Table keyed (neighbour, zone node) with those four fields, and beside them the time of the cell's last ant update, which only the stale-entry rule (row below) reads | as written |
| IntraRT "times visited" field: defined, never used by any rule in ch. 4 | [W07] p. 25 | Kept as a counter, read by nothing | unknown: [W07] gives no rule that reads it |
| IntraRT `SeqNo` stops the same forward ant from updating the table twice | [W07] p. 25 | Per-cell last sequence number; a repeat is ignored | as written |
| Ant header: Source, Destination, SequenceNo, Type, Hops, Path, Time; five types: 0 internal forward, 1 external forward, 2 backward, 3 notification, 4 error | [W07] p. 25 | One POD ant header, little-endian, leading version byte (org rule 3); the field widths are ours. Version 2 adds two fields [W07] does not have: `target`, the Path node an external ant is being routed to (transit relays need it, row *Path lists the bordercasters*; unset on intra-zone ants, which is how an external backward ant is told from an internal one), and `travelled`, the hops made (row *Hops an external ant or a data packet may travel*). Data carries its own versioned header: source, destination, target, travelled, the InterRT route | as written (layout: repo choice under org rule 3) |
| (Source, SequenceNo) identifies an ant generation; a node increments its sequence number for every forward or backward ant it sends; duplicates are discarded | [W07] p. 25, p. 27 | Bounded (source, seq) history (org rule 7) | as written |
| Internal forward ants are sent periodically by every node to all its neighbours, with Hops set to the zone radius; they sample paths inside the zone | [W07] §4.1, p. 24, p. 25 | Periodic timer through an injected timer port; Hops = radius | as written (period: a repo choice, below) |
| How an internal forward ant moves past the first hop: a zone-limited flood. On receipt from neighbour n a node applies eq. 4.1 to cell (n, source) unless that cell already holds this SeqNo; it re-broadcasts only the first copy of (source, seq), Hops decremented, while Hops > 0; where Hops reaches 0 the first copy becomes an internal backward ant | [W07] p. 24, p. 25, p. 26 | One-hop broadcast per transmitting node per generation; per-cell SeqNo guard; backward ants only from where the hop budget ends (not from every node reached) | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)). [W07] says only "to all its neighbors" with a blank Destination; the per-cell SeqNo (p. 25) only has a job if copies arrive via several neighbours, and ZRP's intrazone routing floods with a hop limit the same way. Every interior node's column is filled by that node's own forward ants (eq. 4.1 source updates), so replies from every node would add traffic but no column |
| Internal backward ant returns along the forward ant's Path to its source | [W07] §4.1, p. 26 | Unicast back along the recorded path | as written (with `Config::skipRedundantBackward`, default off, some are not sent: Parameters, "Skipped backward ants") |
| Neighbour discovery by the internal forward and backward ants themselves; no separate hello message is described | [W07] p. 23 | Discovery: the first-hop internal forward ant from n creates cell (n, n), hops 1, by its eq. 4.1 deposit. Loss: n's row is removed after 3 internal-ant periods (6 s) with no ant from n, or at once on a unicast transmit failure to n reported through the link-state port | discovery as written; loss: repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): AntHocNet's two detectors ([DDG04] §3.3–§3.4; `Config::helloInterval` × `allowedHelloLoss` = 1 s × 2); [W07] gives no loss rule, and eq. 4.2 never decays a silent neighbour's own column. **Changed 2026-11-13** (reading (p), maintainer decision, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6860655715)): 2 periods → 3 (`Config::allowedAntLoss`); with the 2 s period of (n), 2 s → 6 s. Evidence: [#109](https://github.com/swarm-routing/HOPNET/issues/109#issuecomment-6860293313) (H2, local diagnostic runs): in `pilot-1`'s congested channel two lost broadcasts removed live neighbours |
| Stale IntraRT entry: how a zone node that is no longer reachable through a neighbour leaves the table, while that neighbour stays | [W07] §4.1, §4.3 | A cell (n, z) that no ant has updated (eq. 4.1 or eq. 4.3) for `Config::neighbourTimeout()` (3 internal-ant periods, 6 s, since reading (p) of 2026-11-13; 2 s before) is removed. It is checked where stale neighbours are purged (`purgeStaleNeighbours()`, on each internal-ant timer), after them. Each removed cell is reported to the observer as a route removal, and the state footprint follows. A repeated SeqNo applies no equation and does not refresh the cell. No new parameter | repo choice (maintainer decision 2026-11-13, [#93](https://github.com/swarm-routing/HOPNET/issues/93)): [W07] gives no loss rule at all (row above), and eq. 4.2 decays a cell only when another neighbour receives a deposit for the same column, so the column of a node that left the zone never decays: its data is sent to the stale next hop and dropped there, no route discovery starts, and bordercasters keep it as a peripheral node. Every live zone node refreshes its column through each neighbour on its paths once per period by its own internal forward ants, so a cell that missed the neighbour timeout's periods is a path that no longer exists; the rule is the neighbour-loss rule applied per cell, and follows its timeout (2 s when accepted, 6 s since (n) and (p), 2026-11-13) |
| Forward-ant pheromone update at the node v_j an ant moves to from v_i, entry (v_i, S): eq. 4.1, φ += ε / (T(v_S, v_i) + w(v_i, v_j)), the "source update" of Islam et al. ([W07] ref. [19]) | [W07] eq. 4.1, p. 26 | Same law | as written (ε: a repo choice, below; the measure of w open, below) |
| Evaporation: every other neighbour's entry in the same column is multiplied by (1 − E), eq. 4.2; it runs on each ant update, not on a timer | [W07] eq. 4.2, p. 26 | Applied inside the update, no periodic decay | as written (with `Config::skipRedundantBackward`, default off, the direct cell is spared: Parameters, "Skipped backward ants") |
| Each ant accumulates the path time T(v_S, v_i) + w(v_i, v_j) as it moves | [W07] p. 26 | Time field of the ant header | as written |
| Backward-ant update for the destination column: eq. 4.3, φ += ε / T′; other neighbours in column D decay by eq. 4.2 | [W07] eq. 4.3, p. 26 | At node v_k, having come from v_b, cell (v_b, D) gains ε / T′ with **T′ = T(S, D) − T(S, v_k)**, the time from v_k to D through v_b. Each Path entry carries the cumulative Time at which the forward ant left that node | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): of the readings of the printed T′ = T(v_k, v_D) − T(v_k, v_b), the time still to go from v_b is 0 on the first backward hop (infinite deposit), and the time already covered contradicts "more pheromone closer to the destination"; this one mirrors eq. 4.1 and is [DDG04] §3.1's backward-ant estimate |
| Next-hop selection rule (for ants and for data) | [W07] p. 25, p. 26 | Standard ACO random-proportional (roulette) selection over the IntraRT column of the destination: neighbour n is chosen with probability φ(n, D)^β / Σ_m φ(m, D)^β over the neighbours m with φ(m, D) > 0, β = 20 for ants and data (Parameters). The column is the packet's current target inside the zone: the destination for intra-zone data; for an external forward ant, the peripheral node it is being sent to while bordercasting, then the destination once a peripheral node finds it in its zone. Inter-zone data is source-routed over the Path nodes of its InterRT record (loose source route, row *Path lists the bordercasters* below): the record fixes the next Path node, and each transit node selects a next hop toward that node by this rule, over the IntraRT column of the next Path node. Internal forward ants carry no destination and select nothing: they flood the zone (row above). Through `swarm-core`'s `swarm-selection` (`selectNextHop`, weights (φ / φ_best)^β, the same distribution without overflow; swarm-routing/ns3-swarm-core#27), or the same rule written in `core/` if that is not merged first | deviation: repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)). p. 25 announces "the pheromone (φ) update and node selection procedure", but only the updates (eqs. 4.1–4.3) follow; no selection rule appears in [W07]. The rule here is the standard ACO one, not HOPNET's; revisit it if [W09] gives the rule |
| Data to a destination inside the zone: found in the IntraRT, and a route always exists because the table is proactive | [W07] p. 25 | IntraRT lookup | as written; how data picks among the neighbours is the row above |
| A data packet is dropped at a node whose pheromone toward the destination is zero on every link | [W07] p. 34 | Intra-zone data (no route): drop and count it. **Inter-zone data** (a loose source route) whose next Path node has no pheromone on any link, **since 2026-11-13**: handled as a data transmission that failed with no other neighbour (row "How a broken link is detected"): at the source its InterRT record goes, a discovery starts under the retry policy and the packet waits; at a Path node or a transit relay a local repair starts ((i)–(m)), or the packet joins the one running. A packet past the travelled bound is still dropped. `Config::noPheromoneIsLinkFailure` (default on; off = the drop) | intra-zone: as written. Inter-zone: deviation, a repo reading (maintainer decision 2026-11-13, reading (r), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6860655715)): the next Path node has left this node's zone, a broken route segment in all but name, which §4.3 repairs; before, the packet was dropped and the source kept its unusable record until it expired. Evidence [#109](https://github.com/swarm-routing/HOPNET/issues/109#issuecomment-6860293313) (H3) |
| InterRT: Destination, SeqNo, Path, Expire; a source route kept until it expires | [W07] p. 27 | Source-route cache with an expiry time | as written (expiry open, below) |
| Data to a destination outside the zone: an unexpired InterRT path is used at once and the packet is source-routed ("self-directed") along it; otherwise route discovery starts | [W07] p. 27 | Source route carried in our data header | as written |
| Route discovery between zones (bordercasting): the source sends an external forward ant to each of its peripheral nodes along IntraRT paths; a peripheral node looks the destination up in its IntraRT, then its InterRT, and otherwise forwards the ant to its own peripheral nodes; repeated until the destination is found | [W07] p. 27, p. 28, Fig. 4.1 | Same. On an InterRT hit the ant follows the stored route: the route's bordercasters join Path ahead of the ant and it is routed to each in turn; not used if one of them is on Path already or Path would overflow (then the node bordercasts) | as written; what follows an InterRT hit is a repo choice accepted by the maintainer on 2026-11-10 ([#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6779349702) (h)): [W07] p. 27 names the lookup only, and an intermediate reply would bypass the destination's generation check |
| Query control: a peripheral node does not bordercast back toward the zone the ant came from, so ants move away from the source | [W07] p. 28, Fig. 4.1 | A bordercaster that received the ant from neighbour c skips peripheral p if p is on the ant's Path, or if c holds the highest pheromone in its IntraRT column p (ties by node id); c is excluded from the first-hop choice toward every kept p. Duplicate external forward ants are dropped at bordercasters (bounded (source, seq) history), not at transit relays. **Since 2026-11-13, on top of it, ZRP's query detection and early termination** (`Config::queryDetection`, default on): every node that handles an external forward ant (the source, a bordercaster, a transit relay) records its query (Source, SequenceNo) with its previous bordercaster, the Path node the first copy was sent from (bounded, `historyCapacity`, oldest first); a transit relay drops a bordercast copy of a detected query from another bordercaster, and copies from the same bordercaster (one bordercast's branches) go on, as does a copy directed at the destination or following a cached InterRT route (not a bordercast); a peripheral node addressed by a copy of a query it detected from another bordercaster still looks the destination up in its IntraRT and InterRT, but does not bordercast. **Since 2026-11-13 ((s), (t)), on top of that:** detection by overhearing, ZRP's QD2 (`Config::queryOverhearing`, default on): the ns-3 adapter receives promiscuously and hands every HOPNET ant addressed to another node to the core, which records a bordercast copy's query with its previous bordercaster as a transit relay does (directed copies, and the node's own queries, are ignored; nothing is sent or stored otherwise); and a random query-processing delay (`Config::queryProcessingDelay`, Parameters): a bordercaster addressed by a copy that found no route in its IntraRT or InterRT and is not covered waits U[0, J) before it bordercasts (never the query's origin: the source, a repair's own ant). In the wait, a copy overheard from another bordercaster covers its zone and cancels the bordercast (a copy it ends itself under (q) covers nothing ([clarified](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6867962574))), and every Path node of a copy it relays, overhears or receives as a duplicate is skipped as a peripheral node. QD2 and the wait's coverage learning act only with `queryDetection` on; the wait itself is set by J alone | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): reproduces the worked example exactly (D skips S and A, sends to K and M) from local state; ZRP's rule (skip nodes in the previous bordercaster's zone) also fits it but needs an extended zone HOPNET does not keep. Transit-relay discard would kill the source's own bordercast when two peripherals share a first hop. Detection and early termination: deviation, a repo reading (maintainer decision 2026-11-13, reading (q), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6860655715)): [W07] p. 28 describes only the skip, as an "overhead-control mechanism"; the added mechanisms are ZRP's bordercast query control (Haas & Pearlman 2001, <https://doi.org/10.1109/90.944341>; the BRP draft, <https://datatracker.ietf.org/doc/draft-ietf-manet-zone-brp/> §3–§4: a node that detected a query counts its zone as covered), adapted to HOPNET's local state; Fig. 4.1's example is unchanged. Evidence [#109](https://github.com/swarm-routing/HOPNET/issues/109#issuecomment-6860293313): under (b) alone every bordercaster bordercast every discovery to all its peripheral nodes and relays never stopped a copy, so a discovery cost hundreds of external-ant transmissions at s = 1 and well over a thousand at s = 2 (`pilot-1` geometry); `false` restores (b) alone for an A/B. QD2 and the delay: deviations, repo readings (maintainer decision 2026-11-13, readings (s) and (t), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6867580858)): the rest of ZRP's bordercast query control (Haas & Pearlman 2001, above, QD2; BRP draft §4 and Appendix E.2, the intended recipient's random delay, `RELAY_JITTER`), deferred in (q) and ADR-0002. Evidence: `pilot-2` ([#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6867103023)) still lost discoveries at s = 2 (`route` drops 51–63 %, 6.4–6.9 M control transmissions per seed). `queryOverhearing = false` and `queryProcessingDelay = 0` restore (q) exactly |
| An external forward ant dies at a peripheral node with no peripheral nodes of its own to send to | [W07] p. 28 | Drop | as written |
| External forward ants carry no hop limit (Hops left blank) | [W07] p. 25 | No TTL beyond duplicate suppression; Path capped (Parameters) | as written; the Path cap is a repo choice (org rule 7) |
| Path lists the bordercasters (with the source and destination), not transit nodes; the peripheral node that finds the destination in its zone sends the ant on along its IntraRT path; between consecutive Path nodes an ant or a data packet is routed hop by hop by the selection rule | [W07] p. 28, Fig. 4.1 | Same; inter-zone data is a loose source route over the Path nodes | as written: the example's Paths ⟨S, D, M⟩ and ⟨T, U, M, D, S⟩ (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)) |
| At the destination: if the ant's sequence number is greater than the stored one, the ant becomes a backward ant (type 1 → 2) and returns along Path; otherwise it dies | [W07] p. 27 | Compared with the highest seq the destination has accepted **from the ant's source**, kept in the bounded (source, seq) history; one backward ant per (source, seq); the destination stores no route back to the source | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): [W07] says "for destination", which taken literally compares another node's counter with the destination's own entry; this is the comparison the stated purpose needs, with no side effect [W07] does not describe |
| The source inserts the backward ant's path in its InterRT and sends data along it | [W07] p. 27 | Same | as written |
| External backward ants update no pheromone | [W07] p. 27 | They carry the path back only | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): §4.2 describes only the InterRT insertion, and IntraRT columns are zone nodes only (p. 25), so a deposit for an out-of-zone destination has no place and no reader |
| Multiple paths: HOPNET "is able to find multiple paths" from a source to a destination | [W07] p. 28 | One InterRT path per destination, inserted by the source only; replaced by a newer generation (higher SeqNo) or a notification ant, removed by an error ant or expiry. Data is not split over paths | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): the InterRT record holds one Path and one SeqNo (p. 27) and the destination returns one backward ant per generation; the claim is read as finding alternative paths over time (generations, local repair) |
| Intra-zone link failure: repaired by the proactive IntraRT maintenance after a short period | [W07] §4.3 | The periodic ants and eq. 4.2; a path that is gone leaves the table by the neighbour-loss and stale-entry rows above | as written (the two loss rules: repo choices, rows above) |
| Inter-zone link failure: the upstream node buffers packets and repairs locally by sending a forward ant to the destination | [W07] §4.3, p. 28, p. 29, Fig. 4.3 | The node M where the data transmission failed sends an **ordinary external forward ant** (type 1) of its own: Source M, M's next SeqNo, handled at M as at any bordercaster (IntraRT, then InterRT skipping a record through the lost segment, else a bordercast). The destination's generation check applies unchanged; the backward ant gives M an InterRT record for the destination that remembers the segment it replaces. One repair per (M, destination); a packet for it that M cannot send meanwhile is buffered. A repair ant that cannot leave (no peripheral node, p. 28) fails at once. After a success, a packet still bound for the replaced segment takes M's record. At the source itself the repair is its own discovery (its record goes; retry policy; nobody notified) | as written; the repair ant is a repo choice accepted by the maintainer on 2026-11-11 ([#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6783813122) (i), [proposal](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6782460458)): [W07] says only "a forward ant to T" (p. 29); M cannot issue S's sequence numbers. Buffer and wait: repo choices, below. A repair at a **transit relay** (between two Path nodes) is reading (m), accepted by the maintainer on 2026-11-11 ([#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6784548894)) (*Unknowns*, review point 3) |
| Repair succeeds: buffered packets go on the new route; a notification ant (type 3) tells the source, nodes it visits remove invalid InterRT routes, and the source replaces its path | [W07] p. 29, Fig. 4.2 | Each buffered packet's route becomes its own prefix ⟨S … M⟩ spliced onto M's new record, loop-erased (when a node recurs, everything between its two visits is dropped). The notification ant: Source M, Destination S, SeqNo the record's (the destination's counter), Path the spliced route; it travels back over S's prefix, Path node to Path node, as an external backward ant (100-hop bound). Every node it passes, transit relays included, removes a record for the destination that goes through M and differs after M from the notification's Path. S inserts the Path through the usual SeqNo rule, so a newer generation it holds stays. A spliced route past the Path cap (100) sends S the error ant instead. No wire change: types 3 and 4 use the version-2 fields | as written; content, travel and "invalid" are repo choices accepted by the maintainer on 2026-11-11 ([#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6783813122) (j), (k)): [W07] p. 29 gives neither the ant's Path nor how it travels, and does not define "invalid" |
| Repair fails (no backward ant "after a period of time"): an error ant (type 4) goes to the source, which restarts route discovery if it still needs the route | [W07] p. 29, p. 30, Fig. 4.3 | Every distinct source of the packets M buffered during the repair (at most 64, the buffer's size; per source the newest packet) gets one ant, notification or error alike. The error ant: Source M, Destination S, M's next SeqNo, Path the packet's old route ⟨S … M, L … D⟩, travelling as the notification ant; every node it passes, S included, removes its record for D through M. The buffered packets are discarded. M's own packets for D, which wait at M for M's discovery and not for the repair, stay held (`InterZone::discards`: Source M and no hop travelled, so one that came back to M goes with the others), and go at once if D is inside M's zone by then. S's next packet for D starts a discovery under the retry policy | as written; which sources and how the error ant travels are repo choices accepted by the maintainer on 2026-11-11 ([#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6783813122) (l)): [W07] says "the source", singular. Keeping M's own packets: repo choice ([#386](https://github.com/swarm-routing/HOPNET/issues/386)), as [W07] speaks of buffering "all the packets it receives" (p. 28) and says neither what a failed repair does with them nor anything of M's own. The period: a repo choice, below |
| A node that leaves and comes back: what it sends, what it forgets, how it starts again | repo choice: [W07] ch. 4 gives no step for either, though nodes "may enter or leave at their will" (p. 1) | Leaving, by a shutdown or a crash: nothing is sent; the others lose the node by the neighbour-loss and stale-entry rows above or by a failed transmission (§4.3). It forgets the IntraRT, the InterRT, every history, and every discovery, repair and bordercast under way (`InterZone::reset()`), and drops the packets it holds. It keeps its SeqNo counter. While down it takes no frame in. Coming back: its internal ants start again at U[0, period), as "First internal ant" (Parameters), and they alone rebuild its zone (the adapter's `DoNodeShutdown`, `DoNodeCrash`, `DoNodeStart`) | repo choice ([#88](https://github.com/swarm-routing/HOPNET/issues/88)): [W07] defines five ant types and none announces a departure, so none is invented, and joining is the ordinary proactive start (§4.1). The state goes because a restarted node must not route on what it knew before. The counter stays because (Source, SequenceNo) identifies an ant generation ([W07] p. 25) and a destination answers only a greater one (p. 27): a counter back at 0 would make the node's new discoveries die at every destination that had answered it before. Without the counter a protocol has to wait instead: AODV, whose node may lose its number, sends no discovery for DELETE_PERIOD after a reboot (RFC 3561 §6.13, <https://datatracker.ietf.org/doc/rfc3561/>); [W07] has no such wait. The histories go, by a planned shutdown as by a crash: a restarted node is a freshly constructed one, as in ARA. So an ant from before the restart that arrives after it is taken as a first one: a source stores the route of an older backward ant, a destination answers an older query once more. Accepted, not guarded against: such an ant must still have been on its way during the restart, its Path visits no node twice, a newer answer replaces the route, and the route expires or is repaired like any other (core test `node-reset-late-ants`). A run with no failure is unchanged |
| Held data when the destination enters the zone: a packet the source holds (Queue) for a destination with no route, which an internal ant then brings into its IntraRT | — ([W07] p. 25 and p. 27 route by the IntraRT, then the InterRT; nothing on packets already waiting) | `Config::resumeOnZoneRoute` (ns-3 `ResumeOnZoneRoute`), **on by default** since 2026-12-25: held packets are offered to `resume()` when an InterRT route to their destination is stored, and also when an internal ant gives the destination's column its first cell (`Outcome::routeReady`), unless a local repair for that destination runs at the node, which resumes on its own backward ant (#5 (i)). Off, the default before: only the InterRT route offers them, so one held before the destination's first IntraRT cell waits out the "Local-repair buffer" timeout and is dropped, while the packets after it go at once ([#304](https://github.com/swarm-routing/HOPNET/issues/304)) | repo choice: [W07] is silent. A route in the IntraRT is a route ([W07] p. 25: the source looks there first), so a packet waiting for one is sent when it appears, as one waiting for an InterRT route already is. On by default since its A/B, with "Local-repair buffer"'s switch, passed the pre-registered rule alone and with that switch (it found no harm on delivery or load in either cell: `results/cells/held-packets-ab/`; maintainer decision 2026-12-25, [#304](https://github.com/swarm-routing/HOPNET/issues/304#issuecomment-8073906147)). The anchor pilots and their confirmation on ns-3.49 (`docs/anchor-verdict.md`) ran without it |
| How a broken link is detected, and what starts a local repair | [W07] §4.3 | A unicast transmit failure through the link-state port (the adapter feeds MAC failures), or the neighbour timeout (6 s since 2026-11-13, (n) and (p); 2 s before). Local repair starts only when a **data** packet's transmission fails and no other neighbour has pheromone toward the next Path node; otherwise the packet takes that neighbour. Since 2026-11-13 ((r)), inter-zone data that finds no neighbour with pheromone toward the next Path node starts it too, as if its transmission had failed (row "A data packet is dropped…"). Table cleanup alone never starts a repair | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): [DDG04] §3.4 (failed unicasts or missed hellos; repair only on a failed data packet) |

## Parameters

The ns-3 module takes every `core::Config` field a study varies as an
attribute of `ns3::hopnet::RoutingProtocol` (#94), its default read from
`core::Config{}` (the adapter repeats no value). Set one from a script on the
helper before `Install`: `HopnetHelper hopnet; hopnet.Set("ZoneRadius",
UintegerValue(3));`, or for every node with
ns-3's command-line syntax, which `routing-compare` and the example accept:
`--ns3::hopnet::RoutingProtocol::ZoneRadius=3` (or `Config::SetDefault`).
Times are doubles in seconds, as in the core. A value the core cannot run
with is refused: by the attribute's checker, or when the node starts.

| Attribute | `core::Config` field | Row |
|---|---|---|
| `ZoneRadius` (≥ 1) | `zoneRadius` | "Zone radius (hops)", "Zone radius, other values studied" |
| `InternalAntPeriod` (s, > 0) | `internalAntPeriod` | "Internal forward ant period" |
| `AllowedAntLoss` (≥ 1) | `allowedAntLoss` | Mechanisms, neighbour discovery |
| `Epsilon` (> 0) | `epsilon` | "ε, the deposit scale in eqs. 4.1 and 4.3" |
| `Evaporation` (in [0, 1]) | `evaporation` | "Evaporation rate E, this implementation" |
| `Beta` (≥ 0) | `beta` | "Next-hop selection exponent β (ants and data)" |
| `DeterministicMath` | `deterministicMath` | "Deterministic math" |
| `DefaultHopTime` (s, > 0) | `defaultHopTime` | "Edge time w(v_i, v_j)" |
| `RouteLifetime` (s, > 0) | `routeLifetime` | "InterRT Expire time" |
| `DiscoveryRetryInterval` (s, ≥ 0) | `discoveryRetryInterval` | "Route-discovery retry policy at the source" |
| `RepairWaitFactor` (> 0), `RepairTimeout` (s, > 0) | `repairWaitFactor`, `repairTimeout` | "Local-repair wait before the error ant" |
| `RepairBufferCapacity` (≥ 1), `RepairBufferTimeout` (s, > 0) | `repairBufferCapacity`, `repairBufferTimeout` | "Local-repair buffer (packets, time)" |
| `PurgeHeldOnExpiry` | `purgeHeldOnExpiry` | "Local-repair buffer (packets, time)" (when an expired packet is dropped) |
| `QueryDetection`, `QueryOverhearing` | `queryDetection`, `queryOverhearing` | Mechanisms, "Query control" (readings (q), (s)) |
| `QueryProcessingDelay` (s, ≥ 0) | `queryProcessingDelay` | "Query-processing delay J" |
| `NoPheromoneIsLinkFailure` | `noPheromoneIsLinkFailure` | Mechanisms, "A data packet is dropped at a node whose pheromone ..." (reading (r)) |
| `ResumeOnZoneRoute` | `resumeOnZoneRoute` | Mechanisms, "Held data when the destination enters the zone" |
| `FloodJitter` (s, ≥ 0) | `floodJitter` | "Flood jitter" |
| `SkipRedundantBackward` | `skipRedundantBackward` | "Skipped backward ants" |

The bounded sizes (the duplicate history, the Path cap, the IntraRT and
InterRT capacities) stay `core::Config{}`'s: the Path cap is also the wire
readers' bound, and none is a parameter a study varies.

| Parameter | Value | Source | Notes |
|---|---|---|---|
| Zone radius (hops) | 2 | [W07] p. 36, p. 37 | The radius of the AntHocNet comparison ("a constant zone radius of 2", Fig. 5.7, Fig. 5.8) |
| Zone radius, other values studied | 2, 3, 4, 5 | [W07] Fig. 5.4, Fig. 5.5, Fig. 5.6 | Sweep against network size (20, 50, 100, 200 nodes); radius 4 in Fig. 5.9 and Fig. 5.10 |
| Zone radius in the AODV comparisons (Fig. 5.1–5.3, 5.12–5.14) | — | unknown | Not stated in [W07] ch. 5, nor in §4 of the held [W09] copy, a print whose maths and inline values are blank, so [W09] is not confirmed silent (review of 2026-11-28, [#267](https://github.com/swarm-routing/HOPNET/issues/267); [#21](https://github.com/swarm-routing/HOPNET/issues/21)) |
| Internal forward ant hop limit | the zone radius | [W07] p. 25 | |
| External forward ant hop limit | none | [W07] p. 25 | "We leave this field blank"; duplicates bound the flood |
| Internal forward ant period | 2 s | repo choice (maintainer decision 2026-11-13, reading (n), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6860655715); was 1 s, maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4), from AntHocNet's `Config::helloInterval`). The 1 s came from AntHocNet's hello, one broadcast per node; HOPNET's internal ant is a radius-2 flood plus a backward ant from every node where the hop budget ends (1 + N₁ + 2·N₂ transmissions per node per period), and at 1 s it saturated the channel in the anchor geometry. Evidence: [#109](https://github.com/swarm-routing/HOPNET/issues/109#issuecomment-6860293313) (H1, local diagnostic runs): 2 s was the best period measured; 5 s was worse, because the neighbour and stale-cell timeouts scale with the period | [W07] p. 24 says only "periodically"; the thesis's main proactive rate |
| ε, the deposit scale in eqs. 4.1 and 4.3 | 1 | repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)): a cell holds only deposits and multiplicative decay, so scaling ε scales every φ alike and leaves φ^β / Σ φ^β unchanged; ε sets units only (any absolute threshold on φ must scale with it) | "a run time parameter provided by the user" ([W07] p. 26), no value |
| Evaporation rate E, range found suitable | 0.20–0.25 | [W07] p. 33 | "We found the evaporation rate of 20% to 25% to be suitable" |
| Evaporation rate E, value used in the figures | — | unknown | Only the 20–25 % range is given, in [W07] p. 33 (§5.4) and in §4 of the held [W09] copy, a print whose inline values are blank (review of 2026-11-28, [#267](https://github.com/swarm-routing/HOPNET/issues/267); [#21](https://github.com/swarm-routing/HOPNET/issues/21)) |
| Evaporation rate E, this implementation | 0.20 | repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)): the lower end of the 20–25 % range [W07] p. 33 found suitable, so the slowest rate the thesis endorses (0.10 was too slow: ants cycled) | Revisit if [W09] gives the value |
| Evaporation rate E, a value that fails | 0.10 | [W07] p. 33 | Too slow: "the ants travel in a cycle" |
| Edge time w(v_i, v_j) | (Q_mac + 1) · T̂_mac at the sending node, T̂_mac a running average of the MAC service time with α = 0.7; 3 ms before the first MAC sample | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): AntHocNet's per-hop estimate ([DDG04] §3.1–§3.2, α = 0.7; `Config::hopTimeSec` = 3 ms, sourced there to Ducatelle's 2007 thesis), so both anchor arms measure path time alike; local and deterministic | "the time period on each edge" ([W07] p. 26), no measure. Supplied to `core/` through an injected link-metric port |
| Initial pheromone of a new IntraRT cell | none (0 until the first deposit) | repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)): the cell is created by its first eq. 4.1 or 4.3 deposit, so there is no extra constant, and a neighbour with no pheromone is never a candidate, consistent with the drop rule of [W07] p. 34 | [W07] gives no value |
| Next-hop selection exponent β (ants and data) | 20 | repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)): AntHocNet's `Config::betaAnts` and `Config::betaData` defaults (20), sourced there to Ducatelle's 2007 thesis; [W07] gives no selection rule (Mechanisms) | One value for ants and data, as AntHocNet; [DDG04] §3.2–§3.3 instead squares pheromone for data only. Revisit with the rule if [W09] gives it |
| Deterministic math (`Config::deterministicMath`, ns-3 attribute `DeterministicMath`) | on (default): next hops are drawn with `det::selectNextHop` (swarm-core v2.2.0, `det::pow`, the same bits on every platform); off: swarm-core's `selectNextHop` (libm `pow`) | repo choice (maintainer decision [swarm-routing/swarm-core#113](https://github.com/swarm-routing/swarm-core/issues/113#issuecomment-7257671219), "Proceed with all"): each protocol core adopts the deterministic math behind a switch, A/B'd before the default moved; on by default since the A/B was exactly zero in both families (maintainer decision, swarm-routing/HOPNET#279, 2026-11-29) | Off is byte-identical to before the switch. HOPNET's eq. 4.2 evaporation is a plain multiply by 1 − E (no `pow`), so selection is the only call that changes |
| InterRT Expire time | 3 s after the last use, refreshed each time data is sent on the path | repo choice (maintainer decision 2026-11-10, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)): RFC 3561 §10 `ACTIVE_ROUTE_TIMEOUT`, AODV being [W07]'s baseline (§5.2); refresh-on-use is AODV's rule, not [W07]'s | "for a certain period of time" ([W07] p. 27). A fixed 3 s lifetime would rediscover a working route every 3 s at one packet per second |
| Local-repair wait before the error ant | 5 × the lost path's estimated delay; 1 s when there is no estimate (a transit node has none: the data header carries no path time; only a record of M's own through the lost segment gives one) | repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)): AntHocNet's `Config::repairWaitFactor` (5, from [DDG04] §3.4) and `Config::repairTimeout` (1 s); the estimate is the Time the ants carried over the lost path | [W07] p. 29 says only "after a period of time" |
| Local-repair buffer (packets, time) | 64 packets, 3 s per packet | repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)): AntHocNet's ns-3 pending queue (`m_queue(64, Seconds(3))`, the `QueueTimeout` default) | Bounded (org rule 7); [W07] gives no size. `Config::repairBufferCapacity` / `repairBufferTimeout`: the adapter's queue holds the packets (HOPNET golden rule 10); the core bounds the sources a repair tells by the capacity. When an expired packet is dropped: a timer for the oldest held packet drops each at its own expiry, as the 3 s per packet reads (`Config::purgeHeldOnExpiry`, ns-3 `PurgeHeldOnExpiry`, **on by default** since 2026-12-25). Off, the default before: a packet is never sent after its 3 s, but it is dropped only at the adapter's next Hold, Resume or internal-ant tick, so it stays held and counted up to `repairBufferTimeout + internalAntPeriod` (5 s at the defaults) ([#305](https://github.com/swarm-routing/HOPNET/issues/305)). That is a repo choice ([W07] gives no buffer), on by default since its A/B, alone and with `resumeOnZoneRoute`, passed the pre-registered rule and showed no statistically significant difference on its own (`results/cells/held-packets-ab/`; maintainer decision 2026-12-25, [#305](https://github.com/swarm-routing/HOPNET/issues/305#issuecomment-8073906408)). The anchor pilots and their confirmation on ns-3.49 ran without it |
| Route-discovery retry policy at the source | at most one discovery per destination per 3 s, while data for it waits | repo choice (maintainer decision 2026-11-13, reading (o), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6860655715): equal to the 3 s hold, so a held packet waits for at most one discovery of its own; was 1 s, maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4), AntHocNet's `Config::reactiveRetryInterval`). Evidence: [#109](https://github.com/swarm-routing/HOPNET/issues/109#issuecomment-6860293313) (H4): under load a discovery took longer than 1 s (median first delivery 4.8 s in `pilot-1`), so each queued packet started another network-wide bordercast | [W07] p. 29 says only "re-initiate" after an error ant |
| Query-processing delay J (a bordercaster waits U[0, J) before it bordercasts) | 0.1 s | repo choice (maintainer decision 2026-11-13, reading (t), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6867580858)): [W07] has no delay, and the BRP draft names `RELAY_JITTER` without a value; uniform from 0, as RFC 5148 §5.3 (<https://datatracker.ietf.org/doc/rfc5148/>) recommends for a forwarded message. At most 0.1 s per bordercast level, small beside `pilot-2`'s median route setup (above 1 s), and about 15 times the unloaded two-hop time (2 × the 3 ms edge time), so a neighbouring bordercaster's copies can arrive in the window | Drawn from the node's `IRng` (org rule 5); not added to the ant's Time. 0 turns it off. Bounded: at most `historyCapacity` bordercasts wait; past that one goes at once. Not added to the local-repair wait: a repair's own ant leaves at once, but the bordercasters it reaches wait like any others, so a repair ant crossing k of them comes back up to k · J later, and a short repair wait (5 × a small path estimate) can end first. Kept as pre-registered; an allowance would be a new reading |
| Flood jitter (a node re-broadcasting an internal forward ant waits U[0, J_f) first) | 0 (off, the default); 0.01 s in its A/B arm (alone, PAIRED-WORSE in both cells: `results/cells/flood-jitter-ab/`); 0.1 s with "Skipped backward ants" (PAIRED-IMPROVED in both cells: `results/cells/skip-backward-ab/`) | repo choice: [W07] p. 25 says only that the ant goes "to all its neighbors", with no delay. Without a delay, two neighbours that receive one copy together hand their re-broadcasts to the MAC at the same instant, and in 802.11's DCF the two copies can collide at a node both reach (not always: the backoffs can part them). A node reached only through such a pair can then miss the other's column. [#306](https://github.com/swarm-routing/HOPNET/issues/306) observed it in ns-3 (`DiamondDiscoveryTestCase`, seed 1, [root cause](https://github.com/swarm-routing/HOPNET/issues/306#issuecomment-7528082658)): in a diamond 2–{3, 4}–5, nodes 3 and 4 relayed node 2's ant at one instant and node 5 received neither copy, node 5 did not become node 2's peripheral node in that run, and the discovery died at node 2. RFC 5148 §5.3 (<https://datatracker.ietf.org/doc/rfc5148/>): a forwarded message waits U[0, MAXJITTER). 0.01 s is about ten airtimes of an ant at 2 Mbps and 0.5 % of the 2 s period | Drawn from the node's `IRng` (org rule 5) only when J_f > 0, so 0 is byte-identical to before the switch; not added to the ant's Time. Bounded: at most `historyCapacity` re-broadcasts wait at a node; past that one goes at once (org rule 7, as the query-processing delay). Only relayed copies wait: a node's own ant leaves at its timer, whose first tick is already drawn U[0, period) (fidelity, "First internal ant"). Default off: it changes the zone flood the anchor pilots ran, so the default moves only on an A/B (`tools/bench/campaigns/flood-jitter-ab.yaml`) and a maintainer decision |
| Skipped backward ants (`Config::skipRedundantBackward`, ns-3 attribute `SkipRedundantBackward`): a node D where an internal forward ant from S ends does not answer it when S already has D's column | off (the default): every ant is answered. On, meant to run with "Flood jitter" at 0.1 s: D sends no backward ant to S when, within the last internal-ant period, D heard a neighbour r re-broadcast D's own internal forward ant and D's cell (r, S) has at most 2 hops (S is r's neighbour); and eq. 4.2 spares the direct cell (n, n) when a copy of n's ant comes through another neighbour | repo choice, a deviation from [W07] p. 26 (every ant is answered; eq. 4.2 evaporates every other cell): [#306](https://github.com/swarm-routing/HOPNET/issues/306#issuecomment-8003173622) counted the ants of the flood-jitter A/B's own cells (seeds 1 and 2). Parting the re-broadcasts repairs the zones, and each node at two hops then answers every period over two hops: internal backward ants go from 61 262 to 185 187 per run in `grid-rwp`, more than the whole rise in load. The skipped ant is redundant by eq. 4.1: r's re-broadcast of D's ant is in S's range too and gives S its cell (r, D). The backward ant also refreshed D's direct cell at the relays; with it gone, copies through common neighbours evaporate that cell and traffic for a neighbour takes detours, hence the second rule | No draw, no new ant and no wire change; off is byte-identical to before the switch. What D heard is kept per IntraRT row, so it is bounded by the table (org rule 7). S can miss a re-broadcast D heard: the cell then lives on the next ones for `neighbourTimeout()` (3 periods). When a neighbour n leaves range but stays in the zone, the spared cell (n, n) keeps winning the selection until the first failed send to n removes the row, or 6 s pass; without the switch evaporation moves traffic to the detour earlier. At a zone radius above 2 an ant that ends R hops away has no 2-hop cell (r, S), so it is answered as before. A/B with "Flood jitter" at 0.1 s, 20 paired seeds (2026-12-24, `results/cells/skip-backward-ab/`): dPDR +5.86 pp [+5.03, +6.69] and dNRL −15.32 [−16.38, −14.26] in `grid-rwp`, +8.31 pp [+5.08, +11.54] and −10.26 [−11.22, −9.31] in `static-mesh`, so the pre-registered rule for #306 holds in both. It stays off by default all the same: it is not [W07]'s mechanism (swarm-routing/.github CONTRIBUTING invariant 9), and no fidelity claim or anchor cites a run with it on |
| Duplicate-suppression history size | 4096 (source, seq) entries | repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)): AntHocNet's `Config::maxHistory` | Bounded (org rule 7); [W07] gives no size |
| Path cap of an ant (external forward ants carry no hop limit) | 100 nodes | repo choice (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)): AntHocNet's `Config::maxPathLength`; a safety bound only (org rule 7), above any path in the scenarios here | [W07] p. 25 leaves the external ant's Hops blank |
| InterRT capacity (destinations) | 4096 | repo choice: a bound only (org rule 7), the size of the duplicate history; a node holds records only for destinations it sends to or repairs toward (#5 (d)), 20 flows in the anchor. A full table drops its expired records, then refuses a new destination | [W07] gives no size |
| Hops an external ant or a data packet may travel | 100, the Path cap | repo choice, accepted by the maintainer on 2026-11-10 ([#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6779349702) (g)): AntHocNet's `Config::maxPathLength` bounds every hop its ants make, and the Path cap row already took that constant; no new one | Sheet review point 2 below. Counted in the `travelled` field; a node does not forward a packet or ant that has made 100 hops |
| IntraRT capacity (cells, neighbour × zone node) | 4096 | repo choice: a bound only (org rule 7), the size of the duplicate history; the anchor's densest point (about 19 neighbours in range, 2-hop zones of about 60 nodes) needs about 1100 cells. A new cell in a full table is refused | [W07] gives no size |
| First internal ant | at U[0, internal ant period) after the start, drawn per node from its seeded stream; every period after that | repo choice: ns-3 plumbing, not protocol behaviour: nodes started at once would broadcast their internal ants in the same instant every period; one draw from the node's seeded stream (org rule 5) spreads them, and the period stays the row above's (2 s) | [W07] p. 24 says only "periodically" |
| Control port | UDP 5545, one-hop datagrams | repo choice: ns-3 plumbing; one port per arm, after AntHocNet's adaptive arms (5541–5544), so the harness counts HOPNET's ants as routing control | [W07] names no transport. The data header (Mechanisms, "Data to a destination outside the zone") rides right after a data packet's UDP header (in front of any other transport), so a reader of the UDP ports, as the harness's control count, still sees a data packet |
| Simulator | GloMoSim (on PARSEC) | [W07] §5.1 | Version not stated; HOPNET implemented at the network layer |
| AODV base scenario: nodes, area | 50, 3000 m × 1000 m | [W07] §5.2 | Varied: 10–190 nodes in Fig. 5.1, 10–200 in Figs. 5.2–5.3 (10, 20, 30, 50, 100, 150, 200; [W07] pp. 33–35); area for those not restated. **Corrected 2026-11-28** ([#267](https://github.com/swarm-routing/HOPNET/issues/267)): was "10–190 nodes in Fig. 5.1–5.3" |
| AODV base scenario: mobility | random waypoint, speed U[0, 10] m/s | [W07] §5.2 | Pause time not stated for the base scenario |
| AODV base scenario: simulated time | 900 s | [W07] §5.2 | |
| AODV base scenario: traffic | 20 CBR sources, one 64-byte packet every 3 s | [W07] §5.2 | Start times not stated |
| AODV base scenario: radio | 802.11, range 250 m, 2 Mbit/s | [W07] §5.2 | Propagation model not stated |
| Runs or seeds per point, confidence intervals | — | unknown | Not stated anywhere in [W07] ch. 5, nor in the held [W09] copy, a print whose inline values are blank (review of 2026-11-28, [#267](https://github.com/swarm-routing/HOPNET/issues/267)); the figures show single curves without error bars. This implementation's runs: ≥ 20 paired seeds per point (org rule 6) |
| AntHocNet comparison: base scenario | 50 nodes, 1500 m × 300 m, random waypoint up to 20 m/s, pause 30 s, 900 s | [W07] p. 36 | "We used the same simulation set up used in AntHocNet [5]" |
| AntHocNet comparison: area sweep | 1500 m to 2500 m long side, 300 m short side | [W07] p. 36, Fig. 5.7 | As [DDG04] Fig. 1 |
| AntHocNet comparison: pause sweep | 0, 10, 30, 70, 100, 200, …, 900 s | [W07] Fig. 5.8, Fig. 5.9, Fig. 5.10 | The area of this sweep is not stated ([DDG04] §4.2 used 2500 m × 300 m) |
| AntHocNet comparison: scaling sweep | scaling factor 1 to 2; edges × factor, nodes × factor², up to 200 nodes in 3000 m × 1000 m | [W07] p. 39, Fig. 5.11 | [W07] starts from 1500 m × 300 m, which × 2 gives 3000 m × 600 m, not the stated end point; [DDG04] §4.2 starts from 1500 m × 500 m, which does. The anchor uses [DDG04]'s start area, 1500 m × 500 m (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)); [W07]'s 1500 m × 300 m is recorded as the thesis's inconsistency. Both were run in the last pilot round (`pilot-3`, `pilot-3-area300`; maintainer decision 2026-11-14, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6870386731)), and neither met A ([`anchor-verdict.md`](anchor-verdict.md)) |
| AntHocNet comparison: traffic, radio range, propagation, MAC | — | unknown | Not restated in [W07] (p. 36) or in §4 of the held [W09] copy (a print whose inline values are blank): both say only that AntHocNet's simulation set-up was reused (review of 2026-11-28, [#267](https://github.com/swarm-routing/HOPNET/issues/267)). [DDG04] §4.1: 20 CBR sources, one 64-byte packet per second, starting in [0, 180] s; two-ray propagation; 300 m range; 2 Mbit/s; 802.11 DCF. [W07]'s own base scenario uses 250 m and one packet every 3 s. The anchor here uses [DDG04]'s values (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)) |
| AntHocNet implementation and its parameters | `swarm-routing/AntHocNet` at the v2.7.0 release commit `3a01ac8`, its defaults (`pilot-1` to `pilot-3` ran on `main`'s `c3230ded`, before the release) | repo choice (maintainer decision 2026-11-13, [#28](https://github.com/swarm-routing/HOPNET/issues/28)): the AntHocNet release that ships in step with this anchor, with [DDG04] as its reference paper; a release commit is fixed, reviewed and citable, where `main` moves | [W07] names none: no simulator port, no source, no parameter. See *The comparison the thesis ran* |
| ZRP comparison scenario | 200 nodes, 5000 m × 1250 m, random waypoint 20 m/s, range 250 m | [W07] p. 42, Fig. 5.15 | From [W07] ref. [45]; ZRP is not an org arm |

## The comparison the thesis ran

**Simulator.** HOPNET was simulated in GloMoSim, version not stated
([W07] §5.1). AntHocNet's own experiments ([DDG04] §4.1, [DDG05] §4.1) used
QualNet.

**Scenarios.** [W07] §5.4 (p. 36) states the base scenario (50 nodes,
1500 m × 300 m, 20 m/s, pause 30 s, 900 s) and says it reuses AntHocNet's
setup from its reference [5], which is [DDG05]. [DDG05] §4.1 does **not**
contain these experiments (its scenarios are 100 nodes in 3000 m × 1000 m and
a 100–1500-node scalability study); they are the three experiments of
[DDG04] §4.2: the long side 1500 → 2500 m ([DDG04] Fig. 1), the pause time
0–900 s ([DDG04] Fig. 2), and the scaling factor 1 → 2 up to 200 nodes in
3000 m × 1000 m ([DDG04] Fig. 3). [W07] p. 39 restates [DDG04] §4.2's
description of the scaling experiment almost word for word.

**AntHocNet's implementation and parameters.** [W07] does not say that
AntHocNet was implemented or run in GloMoSim, and gives no AntHocNet
parameter. The AntHocNet curves in [W07] match [DDG04]'s published AntHocNet
curves, read from both plots:

| [W07] figure (AntHocNet curve) | [DDG04] figure (AntHocNet curve) |
|---|---|
| Fig. 5.7: about 0.965 at 1500 m, a drop near 2300 m, about 0.893 at 2500 m | Fig. 1: about 0.968 at 1500 m, about 0.903 at 2300 m, about 0.895 at 2500 m |
| Fig. 5.11: about 0.961 at factor 1, about 0.914 at factor 2 | Fig. 3: about 0.962 at factor 1, about 0.913 at factor 2 |
| Fig. 5.8 and p. 37: rises from 10 to 30 s, falls until 70 s, then climbs to about 0.98 at 900 s | Fig. 2: about 0.875 at 0 s, a peak near 30 s, a dip near 60 s, about 0.99 at 900 s |

The reading this supports, which the text neither states nor rules out: the
AntHocNet numbers are **[DDG04]'s QualNet results, transcribed**, not a
paired run beside HOPNET. If so, AntHocNet's configuration is recoverable
only as "the IDSIA implementation of [DDG04], with [DDG04]'s parameters, in
QualNet", and the two arms differed in simulator, radio model and very
likely traffic and range. [W09], read in part on 2026-11-24, says no more:
it reuses "the same simulation set up used in the AntHocNet paper" and gives
no AntHocNet configuration of its own. So the thesis's AntHocNet
configuration stays **unrecoverable from [W07] and [W09]** beyond the
scenario.

**The headline trend.** The abstract and ch. 6 claim HOPNET is "highly
scalable for large networks compared to AntHocNet"; the figure is
Fig. 5.11 (p. 43): HOPNET's delivery ratio stays about 0.97 to factor 1.6 and
ends about 0.95 at factor 2, AntHocNet's falls from about 0.96 to about 0.91,
so the gap widens from about +0.01 to about +0.035 (read from the plot). Two
other comparisons cut the other way and belong in the record: in the area
sweep (Fig. 5.7) HOPNET delivers **less** than AntHocNet at every length, and
in the pause sweep with radius 2 (Fig. 5.8) AntHocNet is ahead at long pause
times; HOPNET leads there only with radius 4 between 70 and 400 s
(Fig. 5.9, Fig. 5.10, p. 38).

**Feasibility.** The trend can be put to a paired test in ns-3, but not
reproduced as the thesis measured it:

- *Scenario*: recoverable, as [DDG04] §4.1–§4.2's scaling experiment, which
  the thesis claims to reuse. Where [W07] and [DDG04] disagree (start area,
  range, traffic) or [W07] is silent, [DDG04]'s values are used: 1500 m ×
  500 m start area, 300 m range, one packet per second (repo choice,
  maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)). [W07]'s 1500 m × 300 m start
  area is inconsistent with its own stated end point and is recorded, not used.
- *AntHocNet*: `swarm-routing/AntHocNet` at the v2.7.0 release commit `3a01ac8`
  (maintainer decision 2026-11-13,
  [#28](https://github.com/swarm-routing/HOPNET/issues/28)), whose reference
  paper is [DDG04]. That is closer to the AntHocNet in [W07]'s figures than
  anything [W07] itself specifies, but it is not the same implementation and
  not the same simulator; agreement is judged on direction, not values.
- *HOPNET*: the next-hop selection rule, the internal ant period, ε, the
  evaporation rate and the bounded sizes are now repo choices
  (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)); the next-hop rule is a declared
  deviation, standard ACO roulette selection, to revisit if [W09] gives
  HOPNET's own. The open readings, the edge-time measure and the InterRT
  expiry were pre-registered and accepted (maintainer decision 2026-11-10,
  [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563)); the two review points under *Unknowns* remain.

So the arm does **not** ship as an infeasibility verdict on the AntHocNet
side: the anchor below is testable. If [W09] is read and still leaves the
selection rule open (or until it is read), the HOPNET implemented here is a reconstruction, and the
anchor tests that reconstruction; say so wherever its numbers appear.

## Anchor candidate

Accepted as the anchor (maintainer decision 2026-11-10, [#4](https://github.com/swarm-routing/HOPNET/issues/4)). AntHocNet will be pinned at the v2.7.0 release commit once v2.7.0 ships, and each run states that commit (maintainer decision 2026-11-13, [#28](https://github.com/swarm-routing/HOPNET/issues/28)).

**Verdict (2026-11-14): not reproduced.** Three pre-registered pilot rounds missed threshold A (HOPNET's mean PDR at s = 1 ≥ 92 %), the last at both [DDG04]'s 1500 m × 500 m and [W07]'s printed 1500 m × 300 m, while AntHocNet met B every time. The arm ships as a written infeasibility verdict, and its numbers do not count in comparisons: [`anchor-verdict.md`](anchor-verdict.md). The anchor below was not run.

| Trend | Scenario | Metric | Comparators | Source |
|---|---|---|---|---|
| HOPNET (zone radius 2) delivers more than AntHocNet at every scaling factor, and its lead grows with scale: about +0.01 at factor 1, about +0.035 at factor 2 in the thesis | [DDG04]'s scaling experiment, which [W07] reuses: scaling factor s ∈ {1, 1.25, 1.5, 1.75, 2}, 50·s² nodes rounded to the nearest integer, halves up (50, 78, 113, 153, 200: a repo choice, [DDG04] §4.2 gives only the end points) in (1500·s) m × (500·s) m, random waypoint up to 20 m/s, pause 30 s, 900 s, 20 CBR sources of one 64-byte packet per second, 802.11, 2 Mbit/s, 300 m range (the [DDG04] values where [W07] is silent or inconsistent: repo choice) | Paired by seed, HOPNET minus AntHocNet delivery ratio, ≥ 20 seeds per point: 95 % CI above zero at s = 2, and the s = 2 delta larger than the s = 1 delta (paired difference of deltas, CI above zero). Delay and overhead reported, not gated ([W07] gives neither for this experiment) | AntHocNet (`swarm-routing/AntHocNet` at the v2.7.0 release commit, its defaults, stated with the run) | [W07] Fig. 5.11, p. 39; [DDG04] §4.2, Fig. 3 |

Not gated, recorded as checks on the reconstruction (the two thesis results
that cut against HOPNET): Fig. 5.7 (HOPNET below
AntHocNet as the area lengthens) and Fig. 5.10 (radius 4 ahead of AntHocNet
for pause 70–400 s). A HOPNET that beats AntHocNet in Fig. 5.11's scenario
but not where the thesis says it lost is worth a second look before anyone
calls the anchor met.

## Unknowns

Settled as repo choices by the maintainer decision of 2026-11-10
([#4](https://github.com/swarm-routing/HOPNET/issues/4)), each with its reason
in the rows above: the next-hop selection rule (a declared deviation: ACO
roulette, β = 20), the internal forward ant period, ε, the evaporation rate
used, the initial pheromone, the local-repair wait and buffer, the discovery
retries, the history size and the Path cap; the scenario values where [W07] is
silent or inconsistent ([DDG04]'s); and the anchor.

Settled by the maintainer decision of 2026-11-10 on
[#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563) (the pre-registration golden rule 11 asks for), each
with its reason in the rows above: the T′ term of eq. 4.3, the bordercast skip
rule and where duplicates are dropped, the sequence number the destination
compares, external backward ants (no pheromone, one InterRT path), neighbour
discovery and loss and link-break detection, how internal forward ants move
(a zone-limited flood), the edge-time measure w and the InterRT expiry.

Settled by the maintainer decision of 2026-11-11 on
[#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6783813122) (§4.3's local repair, readings (i)–(l)
of the [proposal](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6782460458)), each with its reason in the rows above: the repair
ant, what the notification ant carries and how it and the error ant travel,
which InterRT routes are invalid, and which sources are told.

Settled by the maintainer decision of 2026-11-13 on
[#93](https://github.com/swarm-routing/HOPNET/issues/93) (the stale-entry
reading, accepted as the issue proposed it), with its reason in the row above:
an IntraRT cell that no ant has refreshed (eq. 4.1 or eq. 4.3) for
`Config::neighbourTimeout()` (2 internal-ant periods then; 3 periods of 2 s
since readings (n) and (p) of 2026-11-13) is removed where stale
neighbours are purged, and each removal is reported as a route removal.

Raised in review of [#23](https://github.com/swarm-routing/HOPNET/pull/23)
and not covered by that decision, so open for the maintainer before `core/`:

1. Whether a node re-broadcasts a later copy of an internal forward ant that
   arrives with more remaining Hops than the copy it already forwarded. With
   "first copy only", a copy that arrived over a longer path can leave nodes
   within the radius unreached.
2. A bound on transit hops between consecutive Path nodes, for external ants
   and inter-zone data. Duplicates are dropped at bordercasters only, the Path
   cap counts bordercasters only, and roulette selection can send a packet back
   and forth between two transit relays. Accepted on 2026-11-10 on
   [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6779349702) (g) with the inter-zone slice
   (a total of 100 hops, the Path cap).
3. A local repair at a **transit relay**. (e) starts a repair wherever a data
   transmission fails with no other neighbour toward the next Path node, and
   that can be a relay between two Path nodes, which (i)–(l) do not cover: a
   relay is not on the packet's route, and no record names it. Proposed as
   (m), **accepted by the maintainer on 2026-11-11** ([#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6784087133)): the relay repairs as a
   Path node does, its prefix being the route up to the Path node before the
   target, then itself; for an error ant, a record holding the two Path nodes
   on either side of M consecutively also runs "through M". `core/` implements
   the proposal so the relay is not a black hole.

Facts about the thesis that stay unknown:
the evaporation rate its figures used, the zone radius of its AODV comparisons, its AntHocNet implementation and parameters, its traffic and radio settings for that comparison, and its runs per point. The held [W09] copy, a print whose maths and inline values are blank, does not state them either; a full copy may (#21; review of 2026-11-28, [#267](https://github.com/swarm-routing/HOPNET/issues/267)).

[W09] is the first place to look for every row above and for HOPNET's own
next-hop rule.
