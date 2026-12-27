# repair-timer-ab: a failed local repair ends when its timer fires, against before

The change test of #362's fix, pre-registered in
[`repair-timer-ab.yaml`](../../../tools/bench/campaigns/repair-timer-ab.yaml) (#382) and run on
2026-12-27: the fix (`head`, c80b5f3) against `main` (`base`, c1c2aff), two families, 20 paired seeds
each (1 to 20).

| Cell | dPDR | d(99th-percentile delay) | dNRL | Verdict |
|---|---|---|---|---|
| `grid-rwp` | +0.56 pp [−0.03, +1.15] | +12.65 ms [−11.85, +38.00] | −0.14 [−0.63, +0.35] | PAIRED-NOISE |
| `static-mesh` | +0.22 pp [−0.03, +0.46] | +34.15 ms [−1.75, +102.75] | −0.04 [−0.10, +0.03] | PAIRED-NOISE |

The rule fixed in the plan holds: in both cells dPDR's 95 % CI does not lie below zero and dNRL's does
not lie above it. So the fix passes. A pass means that no harm on delivery or load was found, not a
gain: every interval includes zero. The delay column is reported and decides nothing, as the plan says.

The fix does act in these cells: the `##RUN##` line differs from the base's in 18 of 20 `grid-rwp`
seeds and 5 of 20 `static-mesh` seeds. That count was made after the run; the rule does not use it.

- `<cell>-repair-timer-ab.txt`: arm `base`; `<cell>-repair-timer-ab-head.txt`: arm `head`. As `ns3-campaign collect` wrote them; each cell's `##PROV##` lines name its commit, image and dependencies.
- `verdicts.txt`: `ns3-campaign verdicts`, its standard output.
- `runs.tsv`: job → GitHub Actions run ID.

Recompute: `ns3-campaign verdicts tools/bench/campaigns/repair-timer-ab.yaml --dir results/cells/repair-timer-ab`.
