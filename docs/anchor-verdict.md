# The HOPNET anchor: written infeasibility verdict

**Status: verdict recorded (2026-11-14). The anchor's claim is not
reproduced.** Three pre-registered pilot rounds ran HOPNET beside AntHocNet
in the anchor's geometry. The last round ran in two scenario variants. Every
generation missed threshold A, while AntHocNet met threshold B in every one.
The maintainer approved the last round (2026-11-14) on the condition that a
miss in both of its generations publishes this verdict, and both missed. The
anchor itself was not run. HOPNET golden rule 12 and org golden rule 6 apply:

- this arm's numbers do **not** count in comparisons until an anchor passes;
- the implementation and every reading stay in the repository, behind their
  switches.

**Note, 2026-12-08: the image.** The pilots ran on `ns3-dev:3.48-optimized`
with routing-bench at ns3-tools `3d279b8`. The maintainer's decision of
2026-12-08 moves every campaign to one shared ns-3.49 image and harness
(https://github.com/swarm-routing/.github/issues/1197#issuecomment-7517798833).
Under its point 3 this verdict keeps its record as run, and it needs one
confirmation run on the shared pins, under the cross-image rule of
swarm-routing/AntHocNet `docs/benchmarks/methodology.md`, before it counts as
a release result. That run is
[#302](https://github.com/swarm-routing/HOPNET/issues/302).

**Status, 2026-12-22: confirmed on the shared ns-3.49 pins.** The
confirmation run `anchor-confirm-349b` (20 paired seeds) read
"No-go (reconstruction)" in both s = 1 cells: A not met, B met. By its
pre-registered rule the verdict is confirmed on 3.49 for the current source
(`73e93ee`). It is not a byte confirmation of the 3.48 pilots, which ran
another source and image. See
[Confirmation on the shared ns-3.49 pins](#confirmation-on-the-shared-ns-349-pins-2026-12-22).

The pilot pre-registrations, results and decisions are in the
[#5](https://github.com/swarm-routing/HOPNET/issues/5) thread, linked below.
The reconstruction it tested is [`fidelity.md`](fidelity.md). Every number
here comes from the scripts (`bench_parse.py --all`, `ns3-campaign verdicts`)
on recorded runs. None was typed from a log.

[W07] is Wang's thesis, <https://mspace.lib.umanitoba.ca/bitstream/1993/20935/1/Wang_HOPNET_a.pdf>.
[DDG04] is AntHocNet's reference paper. Both are listed in
[`fidelity.md`](fidelity.md#sources).

## The claim tested

[W07] Fig. 5.11, p. 39: in [DDG04]'s scaling experiment, HOPNET (zone
radius 2) delivers more than AntHocNet at every scaling factor:

- about 0.97 at s = 1, about +0.01 over AntHocNet;
- about +0.035 over AntHocNet at s = 2.

The anchor ([`fidelity.md`](fidelity.md#anchor-candidate)) tests that trend
paired by seed at ≥ 20 seeds. Before spending the anchor's 20 seeds, each
pilot ran 5 seeds and checked two pre-registered thresholds
(https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6845052808):

- **A:** HOPNET's mean PDR at s = 1 ≥ 92 %, about 5 pp below the thesis's
  0.97, to allow for the reconstruction and the simulator port;
- **B:** AntHocNet's mean PDR at s = 1 ≥ 91 %, so the scenario and harness
  can deliver.

| A | B | Read |
|---|---|---|
| met | met | Go |
| met | not met | Go, with the flag |
| not met | met | No-go (reconstruction) |
| not met | not met | No-go (scenario) |

s = 2 is reported, not decisive.

## The pilot geometry

The pilots ran 20 CBR sources of one 64-byte packet per second, random
waypoint at U[1, 20] m/s with 30 s pauses, 900 s, a 300 m disk range, and
802.11 at 2 Mbit/s. They used routing-bench's `paper` scenario on
`ns3-dev:3.48-optimized` (`sha256:5585a93c…`). The areas were:

- s = 1: 50 nodes in 1500 m × 500 m;
- s = 2: 200 nodes in 3000 m × 1000 m.

The exceptions from [W07], each a row in [`fidelity.md`](fidelity.md):

- the traffic and radio are [DDG04] §4.1's, which [W07] does not restate;
- the disk range replaces two-ray ground;
- the s = 1 area: see `pilot-3-area300` below.

The comparator is swarm-routing/AntHocNet at `c3230ded` with its defaults.
#113 moves the pin to the v2.7.0 release; it was held until this round
was collected.

## What was tried

Every reading below was pre-registered on #5 before its code, and each pilot
before its dispatch.

| Readings | What they are | Where |
|---|---|---|
| (a)–(h) | The reconstruction from [W07] ch. 4: T′ of eq. 4.3, the bordercast skip, duplicates, external backward ants, neighbour discovery and loss, internal-ant movement, edge time, InterRT expiry, the inter-zone slice | [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6757235563), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6781581190) |
| (i)–(m) | §4.3's local repair: repair, notification and error ants, the repair at a transit relay | [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6783813122), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6784548894) |
| (n)–(r) | After `pilot-1`, cutting HOPNET's own control traffic: a 2 s internal-ant period, a 3 s discovery retry, neighbour loss after 3 periods, ZRP query detection and early termination, no pheromone toward the next Path node treated as a link failure | [ADR-0002](adr/0002-cut-control-traffic-after-pilot-1.md), [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6860655715), #109 |
| (s)–(t) | After `pilot-2`: ZRP's query detection by overhearing (QD2), and a random query-processing delay U[0, 0.1 s) before a bordercast | ADR-0002 amendment, [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6867580858) |
| Scenario | The thesis's printed s = 1 area, 1500 m × 300 m (`pilot-3-area300`) | [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6870386731), #119 |

## Evidence

All pilots ran 5 seeds with `--protocols=hopnet,anthocnet` in one invocation
per seed. Each value is the 5-seed mean ± 95 % CI half-width. AntHocNet's
cells are byte-identical across `pilot-1`, `pilot-2` and `pilot-3` (same pin,
same seeds).

| Generation | HOPNET commit | s = 1 HOPNET (A ≥ 92 %) | s = 1 AntHocNet (B ≥ 91 %) | s = 2 HOPNET | s = 2 AntHocNet | Read | Results |
|---|---|---|---|---|---|---|---|
| `pilot-1` | (a)–(m) | 37.36 ± 5.94 | 97.42 ± 1.01 | 7.06 ± 1.84 | 83.58 ± 8.32 | No-go (reconstruction) | [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6858292616) |
| `pilot-2` | `25bfa385`, + (n)–(r) | 89.34 ± 2.10 | 97.42 ± 1.01 | 19.46 ± 4.34 | 83.58 ± 8.32 | No-go (reconstruction) | [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6867103023) |
| `pilot-3` | `61042abd`, + (s)–(t) | **91.92 ± 1.50** | 97.42 ± 1.01 | 25.78 ± 3.06 | 83.58 ± 8.32 | No-go (reconstruction) | [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6873247451) |
| `pilot-3-area300` | `61042abd`, at 1500 m × 300 m | **91.78 ± 1.59** | 97.30 ± 0.34 | — | — | No-go (reconstruction) | [#5](https://github.com/swarm-routing/HOPNET/issues/5#issuecomment-6873247451) |

Paired by seed, HOPNET − AntHocNet in the last round (`ns3-campaign
verdicts`, `PAIRED-WORSE` in every cell):

| Cell | dPDR | d(99th-percentile delay) | dNRL |
|---|---|---|---|
| `pilot-3`, s = 1 | −5.50 pp [−6.58, −4.42] | +1466 ms | +35.7 |
| `pilot-3`, s = 2 | −57.80 pp [−63.96, −51.64] | +1361 ms | +1148 |
| `pilot-3-area300`, s = 1 | −5.52 pp [−7.12, −3.92] | +1754 ms | +34.6 |

What the readings did, as reported (the `--diag` lines on #5, not decisive):

- From `pilot-1` to `pilot-3`, HOPNET's s = 1 PDR rose from 37 % to 92 %, and
  its NRL fell from about 329 to 46.
- In `pilot-3`, HOPNET's s = 1 losses are spread over `route` (4.6–7.3 %) and
  `mac` (5.8–7.2 %) drops. At s = 2, `route` drops are still 48–58 % and
  `chan` drops 17–26 %, with 5.1–5.3 M control transmissions per seed and a
  median route setup of 4.9–52 s. Discovery at scale is what fails.
- *Note, 2026-12-28 ([#399](https://github.com/swarm-routing/HOPNET/issues/399)):*
  the `mac` shares above are too high, as the harness counted a packet that HOPNET
  sent again both as a MAC loss and by its final fate. The `pilot-3` cells are not
  in the repository, so their right value is unknown. In the comparable cell of
  `anchor-confirm-349b` (s = 1) it is 1.61 % instead of 6.26 %, against 5.64 %
  `route`: the losses there are mostly `route`. PDR and the verdict do not use the
  column.

Why each generation is read as it is:

- **`pilot-3`** misses A by 0.08 pp on the mean, its CI straddling 92 %.
- **`pilot-3-area300`**, the thesis's printed geometry, is within noise of
  `pilot-3`: the s = 1 area does not explain the gap.
- **B holds everywhere**, so by the table the miss is the reconstruction's,
  not the scenario's or the harness's.
- **The comparison runs the wrong way.** In the same cells HOPNET is about
  5.5 pp **below** AntHocNet at s = 1, and 58 pp below at s = 2. The thesis
  reports it about 1 pp and 3.5 pp **above**. The anchor's trend, a lead that
  grows with scale, is not approached.

**One deviation in `pilot-3-area300`.** org-bot's swarm-core pin bumps
(#122, #125) merged on `main` while the round was in flight. Its
cells were built on swarm-core `6419567d` (s1–s3) and `e20aad3f` (s4–s5),
not the pre-registered `69664219`. Local runs on the pilot's image digest
settle it. Each used the cell's exact command and the same HOPNET,
routing-bench and AntHocNet commits, with only swarm-core varied:

- every one of the five seeds, built on `69664219`, is byte-identical to its
  CI cell: seeds 1–3 against the cells built on `6419567d`, seeds 4–5
  against those built on `e20aad3f`;
- seed 1 built on `e20aad3f` is byte-identical too.

Byte-identical here means every line except `##PERF##` (CPU time),
`##PROV##` (the commits) and the `##ARGS##` line CI adds. So the results are
those of the pre-registered set. The details are in the results comment.

## What the thesis leaves unrecoverable

Each of these had to be filled by a repository choice
([`fidelity.md`](fidelity.md), the Unknowns section and the rows it cites),
and any one of them could hold the missing points:

- the internal forward ant's period ([W07] p. 24: "periodically");
- the neighbour-loss rule (none given);
- the next-hop selection rule and its exponent β (a declared deviation: ACO
  roulette, β = 20). From [W07] alone; [W09], read in part on 2026-11-24,
  gives the rule's shape (What follows);
- the edge-time measure w (p. 26: "the time period on each edge", no
  measure);
- query control beyond p. 28's bordercast skip;
- the local-repair waits and buffers, and the discovery retry policy;
- the traffic, radio range and propagation of the AntHocNet comparison
  (p. 36 says only that AntHocNet's set-up was reused);
- the simulator port: GloMoSim, with no source released;
- the AntHocNet configuration [W07] ran against (no source, no parameters).

[W07] is also internally inconsistent on the s = 1 area: 1500 m × 300 m,
whose doubling is not the stated s = 2 end point. Both readings have now
been run.

## Verdict

**HOPNET's anchor, [W07] Fig. 5.11, is not reproduced by this
reconstruction.** HOPNET ships as an arm whose anchor is recorded as
infeasible:

- its numbers do not count in comparisons (org golden rule 6);
- the gap is stated here with its evidence;
- every reading remains selectable through its `core::Config` switch for
  anyone who wants to try another.

The maintainer's remark of 2026-11-13 is part of the record: these protocols
"were made for very specific cases and maybe our scenarios are not the strong
scenario for them."

## Confirmation on the shared ns-3.49 pins (2026-12-22)

This addendum is #302's confirmation run. It records the run's own reading;
the 3.48 record above is unchanged.

**The plan.**
[`anchor-confirm-349b.yaml`](../tools/bench/campaigns/anchor-confirm-349b.yaml)
was merged in #340 before its first dispatch. It re-registers
`anchor-confirm-349` (#308), whose frozen tag could not be created
(campaign-tag.yml run 49829315582, HTTP 403). It keeps the last pilot
round's design:

- the three cells: `pilot-s1` (s = 1, 1500 m × 500 m), `pilot-s1-area300`
  (s = 1, 1500 m × 300 m) and `pilot-s2` (s = 2, 3000 m × 1000 m, 200 nodes);
- the same field flags, both arms in one invocation per seed;
- thresholds A and B and the go/no-go table.

It differs in four ways:

- seeds 1-20 instead of 1-5;
- HOPNET at `main`'s `73e93ee` instead of `61042abd`;
- ns3-dev 3.49-optimized at `sha256:3217557e…` (swarm-routing/.github's
  `ns3-image.lock`);
- routing-bench at sim-tools `c0b3238` and AntHocNet at its v2.7.0 release
  commit `3a01ac8`, the shared pins of `benchmark-cell.yml`.

`61042abd` does not build on those pins, so this run evaluates the current
source. Of the commits that changed `core/` or `ns3/` between `61042abd`
and `73e93ee`, the plans name one that moves a default the run uses: #282,
DeterministicMath on. The commits after `828d66c` (#310, #311, #312) ship
default-off. `anchor-confirm-349.yaml` and `anchor-confirm-349b.yaml` list
the commits.

**Provenance.** The 60 cells ran from 2026-12-20 to 2026-12-22 at the tag
`campaign/anchor-confirm-349b` (`73e93ee`). Every `##PROV##` line names the
plan's image digest and the dependency commits swarm-adapter-ns3
`8181a49`, sim-tools `c0b3238` and AntHocNet `3a01ac8`. The cells, run ids
and verdicts are in
[`results/cells/anchor-confirm-349b/`](../results/cells/anchor-confirm-349b/).

**Per arm.** Each value is the 20-seed mean ± 95 % CI half-width
(`bench_parse.py --all`, sim-tools `ee9e664`):

| Cell | HOPNET PDR (A ≥ 92 %) | AntHocNet PDR (B ≥ 91 %) | HOPNET NRL | AntHocNet NRL | Read |
|---|---|---|---|---|---|
| `pilot-s1`, s = 1 | **91.91 ± 0.63** | 97.52 ± 0.26 | 45.15 ± 0.90 | 9.63 ± 0.32 | No-go (reconstruction) |
| `pilot-s1-area300`, s = 1 | **91.55 ± 0.57** | 97.14 ± 0.19 | 44.94 ± 0.78 | 9.90 ± 0.26 | No-go (reconstruction) |
| `pilot-s2`, s = 2 | 23.70 ± 1.65 | 75.97 ± 3.11 | 1405.61 ± 102.92 | 162.49 ± 18.56 | reported, not decisive |

**Paired.** HOPNET − AntHocNet by seed (`ns3-campaign verdicts`, n = 20,
`PAIRED-WORSE` in every cell):

| Cell | dPDR | d(99th-percentile delay) | dNRL |
|---|---|---|---|
| `pilot-s1`, s = 1 | −5.61 pp [−6.18, −5.03] | +1692.00 ms [+1611.50, +1750.45] | +35.52 [+34.73, +36.32] |
| `pilot-s1-area300`, s = 1 | −5.58 pp [−6.19, −4.97] | +1679.25 ms [+1592.40, +1737.75] | +35.04 [+34.31, +35.76] |
| `pilot-s2`, s = 2 | −52.27 pp [−54.87, −49.68] | +1224.50 ms [+1141.10, +1320.45] | +1243.12 [+1148.63, +1337.62] |

**The reading, by the plan's rule:**

- **A is not met in either s = 1 cell, and B is met in both**, so each reads
  "No-go (reconstruction)". The verdict is confirmed on 3.49, with its
  reason unchanged.
- **`pilot-s1` misses A narrowly.** Its mean is 91.91 %, and its 95 % CI
  (± 0.63) includes 92 %. The pre-registered rule reads the mean, not the
  interval, so the cell reads as a miss.
- **The comparison still runs the wrong way.** Paired by seed, HOPNET is
  below AntHocNet in every cell, and the gap grows with scale. The thesis
  reports HOPNET above AntHocNet, by a lead that grows with scale.

**What this run does not show.** 3.48 and 3.49 are different ns-3 releases,
and this run used another HOPNET source. The cross-image rule therefore
compares none of its numbers with a pilot's. This is not a byte confirmation
of the `61042abd` pilots: the pilots' numbers stay the record of the
2026-11-14 verdict, and this run's numbers stand on their own. "Confirmed"
means that the current source, on the shared pins, gives the verdict's
reading again.

## What follows

- **Reopening.** A new pre-registered anchor would need a source that settles
  an item of the list above. [W09], the journal version
  ([`fidelity.md`](fidelity.md#sources)), was read in part on 2026-11-24:
  its prose and appendix pseudocode, without its equations
  (https://github.com/swarm-routing/HOPNET/issues/21#issuecomment-7143286211).
  It settles the shape of one listed item, the next-hop rule: ants explore
  neighbours no ant has yet visited before choosing by pheromone, and data
  inside a zone takes the highest-pheromone neighbour. It also disagrees
  with two repo choices (external ants deposit pheromone; neighbours are
  learnt from hello messages). The scenario, the AntHocNet configuration and
  the s = 1 area stay open. Those readings, each default-off with its own
  A/B, are #21's work (v0.3.0); a new pilot would follow only by the
  maintainer's decision. The verdict above stands: it is about the
  reconstruction that was piloted.
- **#113** (AntHocNet pinned at v2.7.0) is no longer an anchor
  prerequisite; it lands as a plain pin bump.
- **Process.** A dependency pin bump that merges while a campaign is in
  flight changes the later cells. It is noted on #5 for follow-up.
