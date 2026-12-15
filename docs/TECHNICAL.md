# Technical overview

The portable Windows shell derives from the two Nitro Kart Builders. Its WinForms front end and CLI share a worker, a cache lock, dependency validation, cancellation, per-installation key generation and staged output. The Spore adapter uses the same generic ARMv6 lowerer and Ghidra exporter. The two original checkouts are unnecessary.

## Input to ARM64

1. Check the user's IPA SHA-256 and the designated Mach-O member. Map executable sections, Objective-C metadata, switch targets and bounded Thumb/ARM regions.
2. Run the pinned exporter with explicit processor context and compare decoded bytes against the input. Generate LLVM IR for 439 regions covering 349,881 instructions for this profile. Compile position-independent ARM64 objects with NDK r29.
3. Link the native runtime for API 26. Verify ELF machine, JNI entry and 16 KiB alignment. Compile Java and Android resources, derive the icon from the user's input, align, sign locally and verify the package inventory and signature. There is no runtime guest interpreter or JIT.
4. The worker hashes the kit and tool receipts to select a private checkpoint directory. Export and translation receipts cover the files reused. A partial compile can reuse individual objects after checking IR and object hashes. The final APK is signed again on each run. Independent keys produce different APKs.

All exports, intermediate IR, metadata, binaries, imports and local build logs are private. A compiled translation is derived from its input. The public-facing tree contains source and profiles only.

## Runtime and storage

The stable application ID is org.sporecreatures.recomp. The initial 1.0 APK used Android versionCode 24. The multilingual launcher used 25. The HD row alignment update uses 26. All keep versionName 1.0. The launcher reads the Android locale independently of the saved game language. Updating in place also requires the same signing certificate. Game files, saves, display preferences and immutable SCH2 generations have separate lifetimes. Legacy manifests remain readable. The pack reader checks paths, sizes, duplicate entries, table structure and digests before switching generations.

Simulation advances at 36 Hz. Presentation timing is independent. Raw tilt values can refresh each tick while the guest filter keeps its original update interval. Drag operations retain their starting reference frame until classification, then map preview and hit testing to the body. The official localization banks stay in the user input. Only the project action has a separate six-language caption.

## Validation boundaries

Synthetic checks exercise language choice, touch geometry, tilt and pack transactions. An archive hash or texture upload alone cannot establish visual coverage. Report actual device, emulated Android, CPU and static evidence separately.
