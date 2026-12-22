# anchor-confirm-349b: the anchor verdict's confirmation on the shared ns-3.49 pins

The collected cells of the confirmation run of HOPNET's anchor infeasibility
verdict ([`docs/anchor-verdict.md`](../../../docs/anchor-verdict.md),
[#302](https://github.com/swarm-routing/HOPNET/issues/302)). The plan is
[`tools/bench/campaigns/anchor-confirm-349b.yaml`](../../../tools/bench/campaigns/anchor-confirm-349b.yaml),
merged in #340 before its first dispatch. It re-registers
`anchor-confirm-349` (#308), whose frozen tag could not be created.

| File | What it is |
|---|---|
| `pilot-s1-anchor-confirm-349b.txt` | s = 1, 50 nodes in 1500 m × 500 m, seeds 1-20 |
| `pilot-s1-area300-anchor-confirm-349b.txt` | s = 1, 50 nodes in 1500 m × 300 m (the thesis's printed area), seeds 1-20 |
| `pilot-s2-anchor-confirm-349b.txt` | s = 2, 200 nodes in 3000 m × 1000 m, seeds 1-20 (reported, not decisive) |
| `verdicts.txt` | `ns3-campaign verdicts` output: HOPNET − AntHocNet paired by seed, per cell, and the `##PERF##` cost lines |
| `runs.tsv` | the GitHub Actions run of each of the 60 jobs (`<arm>/<cell>-s<seed>`, run id) |

Each seed is one `routing-compare` invocation with
`--protocols=hopnet,anthocnet`, so both arms of a seed share it.

## Provenance

Every one of the 60 `##PROV##` lines names:

- `commit=73e93eeb35cc29fcda654177fe15100dfde4dddc` and
  `ref=campaign/anchor-confirm-349b`. The tag names that commit; it was
  created by campaign-tag.yml run 50679571739.
- `image=ghcr.io/swarm-routing/ns3-dev@sha256:3217557e1c56a2a3b951a9d98fbda84fd406b8d7cf1215de9436c69410d326ad`,
  the plan's `image`.
- `modules=swarm-core@8181a491cff4dbde8b0fdd7b11278fc022b0a172,routing-bench@c0b32385ade735dc4a8cb1bf802e104c4e385713,anthocnet@3a01ac8f5f028ac5478261b8b9d37b36565b8f10,hopnet@73e93eeb35cc29fcda654177fe15100dfde4dddc`.
  These are the three dependency commits of `benchmark-cell.yml` at the
  plan's `ref`, and HOPNET at its `source_sha`.

The runs ran from 2026-12-20 21:04Z (50679687918) to 2026-12-22 06:11Z
(50986524133).

## Reading them

The cells were read on sim-tools `ee9e6649d259ed7aef65dc3b41840a42df27d270`.

```bash
python3 ../sim-tools/python/ns3_tool/bench_parse.py --all results/cells/anchor-confirm-349b/pilot-s1-anchor-confirm-349b.txt
NS3_CAMPAIGN_DISPATCHER=rest python3 ../sim-tools/python/ns3_tool/campaign.py verdicts \
    tools/bench/campaigns/anchor-confirm-349b.yaml --dir results/cells/anchor-confirm-349b
```

The second command reproduces `verdicts.txt`: its three verdict lines on
stdout and its `cost` lines on stderr. The reading
itself is in `docs/anchor-verdict.md`, "Confirmation on the shared ns-3.49
pins".
