# Technical overview

The Builder verifies the supported IPA, exports ARMv6/Thumb code with the pinned Ghidra exporter, lowers it to LLVM IR and compiles native ARM64 objects with Android NDK r29. The runtime targets API 26 with 16 KiB ELF alignment. No guest interpreter or JIT runs on Android.

Simulation retains the original 36 Hz rate. Presentation and raw Android input are handled independently. The launcher, imported game files, original saves and optional HD packs have separate storage lifetimes. HD pack installation validates paths, dimensions, duplicate entries and digests before switching generations.

The Windows GUI and CLI share dependency preparation, verified checkpoints and a persistent local signing identity. Build configuration and pinned inputs are in Builder/native-kit/recipe.json. See [building](BUILD.md), [dependencies](DEPENDENCIES.md) and [HD generation](HD.md).
