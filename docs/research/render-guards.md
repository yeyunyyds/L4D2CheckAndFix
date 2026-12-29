# Three independent render guards — offline staging only

No live hooks or INI entries in this stage. All options default off.
Run g++ -std=c++17 tests/render_guard_policy_test.cpp -o test && ./test from the root.

| Candidate | Required before enabling in the plugin |
|---|---|
| FlexVertex | Verify per-model capacity and reset. Check allocation result even below capacity. Avoid publishing partial flex data. Compare expressions across LODs. |
| DecalVertex | Confirm failed allocation in a dump. Validate post-growth storage. Require transactional rollback of pending vertices, triangle indices, counters and tags. Test with ActiveFix and RenderFix independently. |
| DisplacementShadow | Confirm worker ownership, completion barrier and callback context before serial dispatch. Measure frame time, shadow completeness and recurrence with identical scenes. |

Do not map unverified builds to these adapters. No assumption of a confirmed race or index exhaustion.
