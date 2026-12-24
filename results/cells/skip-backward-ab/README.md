# skip-backward-ab: `FloodJitter` 0.1 s with `SkipRedundantBackward` against off

The A/B pre-registered in [`skip-backward-ab.yaml`](../../../tools/bench/campaigns/skip-backward-ab.yaml)
(#306, #349, #350), run on 2026-12-24. One source commit (baaa4bb), two families, 20 paired seeds each
(21 to 40, which no earlier choice was made on).

| Cell | dPDR, `skip` − `base` | d(99th-percentile delay) | dNRL | Verdict |
|---|---|---|---|---|
| `grid-rwp` | +5.86 pp [+5.03, +6.69] | −1242.40 ms [−1387.55, −1100.75] | −15.32 [−16.38, −14.26] | PAIRED-IMPROVED |
| `static-mesh` | +8.31 pp [+5.08, +11.54] | −1042.95 ms [−1362.65, −719.05] | −10.26 [−11.22, −9.31] | PAIRED-IMPROVED |

The rule fixed in the plan holds: in both cells dNRL's 95 % CI does not lie above zero, and neither
cell reads PAIRED-WORSE. The two switches together cure #306's collisions without added load.

Both stay off by default. They are not the thesis's mechanism, and a mechanism a protocol's sources do
not describe ships off (swarm-routing/.github CONTRIBUTING invariant 9; `docs/fidelity.md`, "Flood
jitter" and "Skipped backward ants"). To use them, set the ns-3 attributes `FloodJitter` to 0.1 s and
`SkipRedundantBackward` to true.

- `<cell>-skip-backward-ab.txt`: arm `base`; `<cell>-skip-backward-ab-skip.txt`: arm `skip`. As `ns3-campaign collect` wrote them; each cell's `##PROV##` names its commit, image and dependencies.
- `verdicts.txt`: `ns3-campaign verdicts`, its standard output.
- `runs.tsv`: job → GitHub Actions run ID.

Recompute: `ns3-campaign verdicts tools/bench/campaigns/skip-backward-ab.yaml --dir results/cells/skip-backward-ab`.
