# Evenwake's Turnip

The driver in Evenwake's APK (`assets/thor/turnip.zip`): Mesa c5ef4bd with the recipe in
[build-universal.sh](../universal/build-universal.sh), then, in this order:

1. `gident-import.patch`: VK_EXT_external_memory_host (ZahakJ, Asterwake+).
2. `ocn-0002-power-constraint.patch` and `ocn-0004-rb-regs-br.patch`: from Ocarina Native (MIT).
3. `python present-copy.py <mesa tree>`: a present needs no queue submission.
4. `oq-copy.patch`: with batched query waits, occlusion results a query slot apart are copied in one block.
5. `fewer-registers.patch`: vertex and compute shaders with more than 8 registers live are ordered to free some first. It
   changes compiled shaders, so the build id (`-Dtu-build-id`, which the pipeline cache is kept by) is a new one.

`meta.json` goes into the zip beside `libvulkan_freedreno.so`. Mesa and these changes are MIT-licensed. A rebuild is not
identical byte for byte.
