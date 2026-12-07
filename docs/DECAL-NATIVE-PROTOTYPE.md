# Native research gate

The C++ clone builder, allocation policy, per-invocation ownership and x86 SEH wrapper are independent research primitives. No game hook, plugin integration, installer, release, or changes to the existing experimental bone-cache branch. The Windows CI workflow builds test executables only.

- The synthetic clone fixture checks branch destinations, call relocation and rejection of a changed allocation window; it is not an exact full DLL verification.
- The native scratch tests use a substitute function with the private clone ABI to check eleven original argument words, aligned heap storage, native/skip decisions, nested ownership, forced OOM, SEH unwind, and concurrent independent allocations.
- Before enabling a live hook: rerun against the exact DLL, verify full live code with ASLR, establish safe installation timing or a verified alternative entry path, check L4N compatibility, run actual generated clone in a controlled game test, and verify ordinary and high-poly decals.
- No claim that tests have passed until actual results are observed. The small-stack threshold and cap remain provisional. The helper rejects repeat allocation in one context; the clone must invoke the helper at most once.
