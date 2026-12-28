# CONTEXT.md — orientation and history

Background an agent or a new contributor needs that does not belong in
`AGENTS.md`: domain notes, current state, glossary, open questions. Read the
section a task needs, not the whole file.

## Current state

The state of the project is in the README's [Status](README.md#status) and in
[`docs/roadmap.md`](docs/roadmap.md). Background: HOPNET was a stretch goal in
AntHocNet v2.5.0 and was never implemented there, so there was no arm and no data
to start from. `core/` was written from [`docs/fidelity.md`](docs/fidelity.md),
which maps the thesis row by row. What is still open in that sheet is the review
against a full copy of the 2009 journal paper (#21).

## Glossary

"Thesis" is [Wang, 2007](https://hdl.handle.net/1993/20935); its journal version is
[Wang et al., 2009](https://doi.org/10.1016/j.adhoc.2008.06.001). A term with no
source is this repository's own.

- **Ant**: a control message. Five types: internal forward, external forward, backward, notification, error (thesis p. 25).
- **Anchor**: the run that must reproduce a paper's own main trend before a protocol's numbers count (AGENTS.md rules 6 and 12).
- **Bordercast**: sending a route request to the peripheral nodes of a zone, not to every neighbour; from zone routing ([Haas & Pearlman, 2001](https://doi.org/10.1109/90.944341); thesis §4.2).
- **Bordercaster**: a node that bordercasts an external forward ant; the nodes an ant's Path lists.
- **Deposit**: the pheromone an ant adds to a cell: the deposit scale ε divided by the path time it measured (thesis eqs. 4.1 and 4.3).
- **Deposit scale, ε**: the constant in that division; the parameter `epsilon` (thesis p. 26).
- **Evaporation, E**: the share of pheromone the other neighbours' cells of a column lose when an ant adds a deposit to that column (thesis eq. 4.2).
- **Error ant**: tells the source that a local repair failed (thesis p. 29).
- **External ant**: an ant that travels between zones to find a destination (thesis §4.2).
- **Internal ant**: an ant that stays in its source's zone and keeps the IntraRT fresh (thesis §4.1).
- **IntraRT**: a node's table of its own zone: a cell per neighbour and zone node (thesis p. 25).
- **InterRT**: a node's table of routes to destinations outside its zone (thesis p. 27).
- **Local repair**: the node at a broken link looks for a new route itself and holds the packets meanwhile (thesis §4.3).
- **Notification ant**: tells the source the route a local repair found (thesis p. 29).
- **Path**: the bordercasters an external ant went through, with its source and destination, not the nodes between them (thesis p. 28).
- **Peripheral node**: a node exactly the zone radius away (thesis p. 23).
- **Pheromone**: the value of a next hop toward a zone node; higher means faster paths, chosen more often (ant colony routing: [Di Caro et al., 2005](https://doi.org/10.1002/ett.1062)).
- **Query detection, overhearing**: a node remembers the route requests it relays or overhears, so that a zone already asked is not asked again ([Haas & Pearlman, 2001](https://doi.org/10.1109/90.944341)).
- **Reading (a) to (t)**: a decision on what the thesis leaves open, by its letter on [#5](https://github.com/swarm-routing/HOPNET/issues/5).
- **Transit relay**: a node that forwards an ant or a packet between two Path nodes.
- **Zone, zone radius**: every node within a given number of hops of a node; that number (thesis p. 23).

## Open questions

- Which AntHocNet configuration did the thesis compare against, and can its scaling claim be reproduced as an anchor? (AGENTS.md rule 12.) Partly answered in [`docs/fidelity.md`](docs/fidelity.md) (*The comparison the thesis ran*): the thesis names no AntHocNet implementation or parameter, and its AntHocNet curves match the published QualNet results of Di Caro, Ducatelle & Gambardella (PPSN 2004), so they look transcribed rather than rerun. The scenario is recoverable from that paper and the trend is testable as a paired anchor against `swarm-routing/AntHocNet`; the journal version (Ad Hoc Networks 2009, not held) may say more.
- The thesis never gives HOPNET's next-hop selection rule (and leaves the ant period, ε and the timers open). `core/` is written with each of them as a repo choice recorded in [`docs/fidelity.md`](docs/fidelity.md) (maintainer decisions on #4 and #5); whether the 2009 journal paper settles any of them is the review in #21.
