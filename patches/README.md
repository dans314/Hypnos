# Patches to pinned dependencies

## iroi-memory-fixes.patch (Befaco/Iroi @ eaf407b)

Found by the null test (two renders of the same settings differed) and by fuzzing the
engine under AddressSanitizer. Each fix is marked `// Hypnos:` in the code. They change
nothing in normal operation; they make results repeatable and remove crashes and leaks.

| File | Problem | Fix |
|---|---|---|
| `DelayLine.h` | New delay memory was read before anything was written to it | Clear the buffer when it is created |
| `DelayLine.h` | `readAt()` could read one sample past the end of the buffer (ambience diffusers) | Wrap the index a second time |
| `Echo.h` | The constructor read `echoDensity_` before setting it | Set it to 0 first |
| `Filter.h` | The comb filter's second tap could read one sample before the start of its line (seen as an occasional pluginval crash while fuzzing parameters) | Wrap the index a second time |
| `Iroi.h` | The two DC-blocking filters were never freed (a small leak on every sample-rate change) | Free them in the destructor |

Known and left alone: `Modulation` does not free its seven LFO shape objects when it is
rebuilt (a few hundred bytes per sample-rate change).

These are worth sending upstream to Befaco.

CMake applies the patch once after downloading Iroi (`cmake/ApplyPatch.cmake`).
