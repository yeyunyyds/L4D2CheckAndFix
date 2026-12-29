# Three independent render guards — offline staging only

Experimental profile checks only. No crash protection is installed by these three options. Set individual Probe keys under [RenderGuardDiagnostics] to 1 and fully restart. At launch, check the CAF log for profile=matched, unverified or missing. A match identifies the on-disk DLL only. No game memory is changed by these checks. Existing guards retain their own settings.
Run g++ -std=c++17 tests/render_guard_policy_test.cpp -o test && ./test from the root.

| Candidate | Required before enabling in the plugin |
|---|---|
| FlexVertex | Verify per-model capacity and reset. Check allocation result even below capacity. Avoid publishing partial flex data. Compare expressions across LODs. |
| DecalVertex | Confirm failed allocation in a dump. Validate post-growth storage. Require transactional rollback of pending vertices, triangle indices, counters and tags. Test with ActiveFix and RenderFix independently. |
| DisplacementShadow | Confirm worker ownership, completion barrier and callback context before serial dispatch. Measure frame time, shadow completeness and recurrence with identical scenes. |

Do not map unverified builds to these adapters. No assumption of a confirmed race or index exhaustion.
