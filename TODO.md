# esp32mac3 roadmap

Proposed work in priority order. See [Development](README.md#development) for the current project.

1. **Separate LC III execution cost from presentation.** Run identical Finder
   and active drawing workloads on the LC II and LC III. Profile Musashi, the
   MMU and Sonora by frame on the Tab5. If fetch is a major cost, try one
   RAM/ROM fast path with checks for mapping changes, page boundaries and
   unchanged guest output.

2. **Scope 68030 MMU fault delivery.** Start with a host guest program that
   touches an unmapped or write-protected page. Check translation, fault
   status, stack frame and restart behavior against a 68030 reference. Boot
   both models as regression checks before trying virtual memory.

3. **Exercise the 12-inch display on the Tab5.** Boot the LC II and LC III into
   512×384 with Thousands enabled, change depth and restart from the saved
   selection. Compare colour ramps with the host and check the LC II’s expected
   depth limit at 640×480.
