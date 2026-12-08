# Independent sparse cache reference model

This is an offline design experiment extending DECAL-CACHE-CAPACITY.md. It is not a StudioRender patch, a binary-compatible layout, or a replacement runtime cache. The original v0.5.1 active repair is unchanged.

## Design

Separate the declared extent of each logical mesh from the number of values actually cached. A cache session has explicit begin/reset operations, a bounded descriptor count, a bounded materialized-value count, and copy-in/copy-out access. Missing data, incompatible extents and invalid indexes produce distinct results. Duplicate insertions keep the original value and do not consume budget. Failed insertions do not change accounting. Model keys are isolated and all old state is cleared at session change.

The reference implementation uses ordered maps for clarity and deterministic behavior. It is single-owner, not thread-safe, and intentionally not optimized for per-vertex runtime performance. Its limits count entries rather than actual allocator bytes. A real implementation would require measurement of dense versus sparse workloads, allocation overhead, storage alignment and supported integration/lifetime semantics. No inference is made about actual engine cache consumption or the cause of the reported null read.

## Verification

Synthetic test declares an extent of 200,000, stores only three values across two meshes, and checks duplicate writes, descriptor mismatch, missing descriptors, budget exhaustion, index validation, key separation and session reset. The exact independent prototype and test passed a local GCC C++17 run with warnings-as-errors and address/undefined-behavior sanitizers. The Windows x86 research workflow additionally builds and executes this test; its result is tracked separately. Allocator-failure handling is present, but real allocation failure has not been injected.

## Decision

The model is an executable specification of cache ownership and logical range versus actual occupancy, not a candidate to deploy. Before selecting dense, sparse or hybrid storage, gather representative occupancy and lifecycle evidence using local supported diagnostics and crash reports. No new runtime hooks, release, or merge in this change. No new installation or gameplay test required for this commit.
