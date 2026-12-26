# Hypotheses (written before running the benchmarks)

H1. With small updates (5 keys per version) delta storage and the persistent tree each use
    at least 10x less memory than full copy. Refuted if either saving is below 10x.
H2. Going from 50 to 1000 versions, old-version read time of delta (no checkpoints) grows
    at least 5x, while the tree grows less than 2x. Refuted otherwise.
H3. When each version changes 30% of the keys, the tree loses its memory advantage
    (it uses at least 0.8x the memory of full copy). Refuted if it uses less than 0.8x.
