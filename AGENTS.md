# PROJECT MANDATE — NATIVE ORIGINAL XBOX REWRITE

## Current work restriction — user directive, 2026-12-17

Work on code only until the implementation is complete and the only
remaining prerequisite for testing is prepared assets. This takes precedence
over earlier directions to prepare or validate assets during implementation.
Do not access game images, extract, unpack, convert, inspect or stage game data,
or touch the private testing folder during this phase. Installer source code
is in scope, running it on game data is deferred. Leave existing assets and
generated data untouched. Defer non-code edits except this requested instruction.
The integrated runtime testing gate and hardware authorization still apply.

## 1. Primary objective

This project currently uses PS2Recomp or a similar static recompilation architecture.

The objective is to transition to a purpose-built, native original Xbox implementation while preserving the original game's appearance, sound, behavior, timing, and gameplay.

The existing recompilation serves as a behavioral reference and source of implementation knowledge. The finished architecture must be designed specifically for the original Xbox.

This mandate applies exclusively to this repository.

Write this entire mandate into the repository's AGENTS.md before beginning implementation. Preserve existing unrelated repository instructions.

Read AGENTS.md at the beginning of every development cycle, after every context reset, and at the end of every turn. Treat these instructions as standing project requirements.

## 2. Target hardware

The exclusive runtime target is the original Microsoft Xbox.

- Stock 733 MHz Pentium III-derived processor
- NVIDIA NV2A GPU
- 64 MB unified system memory
- Native Xbox executable (default.xbe)
- Stock CPU and GPU clock speeds
- Native Xbox controller support
- Native Xbox audio support
- Xbox hard drive installation
- 480p and 720p support

Performance requirements:

- Sustained 60 FPS is mandatory in every gameplay mode at both resolutions, including worst-case multiplayer.
- Display one distinct gameplay frame on every refresh of the native nominal 60 Hz output. Use the actual hardware refresh rate, including 60000/1001 Hz (about 59.94 Hz) where applicable.
- The hard frame budget is one refresh period (1000 / refresh rate in Hz) in milliseconds. This is about 16.667 ms at 60 Hz or 16.683 ms at 60000/1001 Hz.
- Use the exact refresh period for timing. A lower refresh mode or rendering every other refresh cannot satisfy this requirement.
- Preserve original simulation speed independently of rendering speed.
- Design for worst-case gameplay scenarios, including multiplayer where applicable.
- Apply the same performance standards to both 480p and 720p.
- Do not assume expanded-memory Xbox hardware.

Any missed gameplay refresh or repeated gameplay frame fails the performance requirement, regardless of average FPS.

## 3. Xbox development environment

Assume no previous knowledge of original Xbox development.

Familiarize yourself with the following technologies before making architectural decisions.

### NXDK

https://github.com/XboxDev/nxdk

The open-source original Xbox development toolchain.

Investigate the installed development environment, including:

- NXDK
- Clang
- LLVM
- MSYS2
- CMake and Make
- Xbox executable generation
- Xbox kernel interfaces
- Xbox-compatible C and C++ runtime libraries
- Existing Xbox development utilities

Check C:\nxdk and C:\msys64 for existing installations.

### pbkit

Study the graphics library included with NXDK.

Understand:

- Direct NV2A command submission
- Push buffers
- Vertex buffers
- Index buffers
- Texture memory
- Render targets
- Depth and stencil buffers
- GPU register configuration
- Framebuffer presentation
- Vertical blank synchronization
- CPU and GPU resource ownership
- GPU memory alignment and allocation

### NV2A

Understand the capabilities and limitations of the original Xbox GPU.

Investigate:

- NV2A vertex shaders
- Vertex shader instruction and constant limits
- Hardware transformation and lighting
- Hardware skeletal transformation
- Register combiners
- Texture shaders
- Texture swizzling
- DXT texture compression
- Multitexturing
- Hardware blending
- Hardware depth testing
- Hardware clipping
- GPU-friendly vertex formats

Design around actual NV2A capabilities. Do not assume modern graphics hardware features are available.

### Additional Xbox technologies

Investigate and use where appropriate:

- Xbox kernel APIs
- Xbox filesystem and memory management
- Native Xbox hardware audio mixing
- Compatible DirectSound implementations and libraries
- SDL2 controller support through NXDK
- Xbox debugging and deployment utilities
- Native hardware diagnostics

Inspect installed development tools before assuming additional installation is necessary.

## 4. Existing reference implementation

You have explicit permission to inspect the following local repository for read-only architectural reference:

C:\Programming\GitHub\TimeSplitters

Pay particular attention to:

- src\xbox\native
- src\xbox\pbkit
- src\xbox\tools
- Native Xbox Makefiles
- Native vertex shaders
- Native geometry conversion
- Native texture conversion
- Native animation systems
- Xbox audio implementation
- Memory allocation and residency
- Native rendering submission
- Hardware measurement infrastructure
- Installation and packaging utilities
- Hardware deployment procedures

Use this repository to understand existing solutions to Xbox development problems and avoid unnecessarily rediscovering the toolchain.

Do not modify the reference repository.

Do not assume every implementation in the reference repository is complete, correct or appropriate for this game. Independently verify its applicability.

All new project work, generated files, temporary files, builds and logs must remain inside the current project's repository.

## 5. Architectural mandate

This is a native Xbox architecture rewrite.

Incremental optimization of an existing PS2 runtime is not the objective.

Massive rewrites are explicitly authorized, including complete replacement of major engine systems.

Eliminate PS2 architectural dependencies from the production runtime.

Replace the following systems wherever present.

| Existing architecture | Native replacement |
|---|---|
| VU0 execution or emulation | Native C++ or NV2A shaders |
| VU1 execution or emulation | Native Xbox geometry and NV2A shaders |
| PS2 DMA chains | Native Xbox resource and command structures |
| VIF command processing | Direct native geometry submission |
| GIF packet decoding | Native Xbox draw commands |
| GS register emulation | Native NV2A rendering state |
| PS2 display-list construction | Native scene submission |
| PS2 scratchpad emulation | Purpose-built native memory structures |
| Runtime geometry conversion | Offline-converted Xbox geometry |
| Runtime texture conversion | GPU-ready Xbox texture assets |
| CPU vertex transformation | GPU vertex shaders |
| CPU skeletal deformation | GPU skeletal transformation where appropriate |
| SPU2 emulation | Native Xbox audio playback and mixing |
| IOP emulation | Native Xbox platform services |
| PS2 filesystem emulation | Native Xbox filesystem access |
| Translated EE execution and dispatch | Native C++ gameplay systems |
| Emulated PS2 memory architecture | Purpose-built native memory management |
| PS2 synchronization primitives | Native Xbox synchronization |

Do not retain PS2 execution paths as production fallbacks.

Do not spend development cycles accelerating:

- VU instruction interpretation
- VU instruction translation or replay
- PS2 DMA traversal
- VIF decoding
- GIF decoding
- GS register translation
- PS2 display-list generation
- Emulated processor state
- Translated instruction dispatch
- Unnecessary emulated memory accesses

Preserve original game algorithms, rules, data, timing and behavior.

Reuse suitable existing source code and recovered gameplay logic when it can operate independently of PS2 architecture.

Do not rewrite platform-independent algorithms merely for the sake of rewriting them.

The original game's behavior remains authoritative.

## 6. Baseline and rewrite policy

Determine which of the following conditions applies before implementation.

### Condition A — Existing Xbox build with sufficient measurements

If a functioning Xbox build already exists and sufficient performance measurements are available:

- Use those measurements.
- Do not repeat baseline testing.
- Proceed directly to architectural assessment and rewriting.

### Condition B — Existing Xbox build without sufficient measurements

If a functioning Xbox build already exists but adequate measurements are unavailable:

- Prepare one comprehensive instrumented baseline build.
- Perform one representative baseline testing round.
- Capture all major subsystem costs in that round.
- Include demanding gameplay scenarios where available.
- Use the resulting measurements to establish rewrite priorities.

Do not perform repeated exploratory baseline runs.

### Condition C — Fresh project without a functioning Xbox build

If no functioning Xbox build exists:

- Proceed directly to native architecture design.
- Use source inspection, existing measurements, asset analysis and estimated workload costs.
- Identify architectural bottlenecks without requiring an intermediate Xbox implementation.
- Clearly distinguish estimated costs from measured costs.
- Do not port the existing PS2 runtime to Xbox solely to establish baseline performance.
- Do not create an intermediate emulation-based Xbox build for profiling.

### Mandatory implementation cycle

Once the baseline assessment is complete, undertake the full native rewrite in one uninterrupted implementation cycle.

NO RUNTIME TESTING UNTIL THE INITIAL NATIVE REWRITE IS COMPLETE.

This includes:

- No incremental hardware testing.
- No incremental emulator testing.
- No exploratory gameplay runs.
- No isolated rendering demonstrations.
- No standalone performance demonstrations.
- No A/B testing cycles.
- No repeated profiling builds.
- No intermediate visual experiments.

Compilation, linking, static analysis, source inspection, offline asset validation and build verification are permitted throughout implementation.

Resolve problems through source analysis and existing evidence wherever possible.

The first subsequent runtime test must contain the completed initial native rewrite and comprehensive diagnostics.

The purpose of the first runtime test is to validate the integrated implementation and identify remaining genuine problems.

Do not reinterpret individual subsystem completion as permission to begin runtime testing.

## 7. Performance-driven development priorities

Before beginning implementation, inventory every major runtime subsystem.

Examine all available performance measurements.

Produce a ranked table using the following format.

| Priority | Subsystem | Measured or estimated cost | Architectural cause | Native replacement | Expected recovery | Status |
|---|---|---|---|---|---|---|

Include all relevant systems, such as:

- Rendering submission
- Geometry processing
- Command traversal
- CPU scene preparation
- GPU backend work
- Vertex transformation
- Skeletal animation
- Character processing
- Prop processing
- Visibility determination
- Collision detection
- Physics
- AI
- Player processing
- Audio processing
- Asset streaming
- Memory management
- Synchronization
- GPU waiting
- Frame presentation

Rank these by actual or reasonably estimated severity.

Do not assume the ordering above is the correct ordering for this particular game.

Record the completed priority table in AGENTS.md.

This table becomes the authoritative development order.

Always work on the highest-impact remaining architectural bottleneck.

Before each major rewrite, establish:

1. What work is currently being performed?
2. Why does that work exist?
3. Is it necessary on Xbox?
4. Can it be eliminated entirely?
5. Can it be performed during installation?
6. Does it belong on the CPU or GPU?
7. How much frame time could realistically be recovered?
8. What memory costs or savings are expected?
9. What original behavior must be preserved?
10. What dependencies must be resolved?

Clearly identify uncertainty.

Do not fabricate measurements or claim estimated savings as verified gains.

Account for overlapping subsystem timings. Never add overlapping measurements together or credit the same eliminated workload twice.

Do not invent competing priorities.

Do not abandon major architectural work to pursue:

- Individual level fixes
- Individual model fixes
- Isolated animation variants
- Cosmetic improvements
- Menu refinements
- Minor rendering adjustments
- Small speculative optimizations
- Unverified theoretical bottlenecks

An exception is justified only when a demonstrated problem prevents higher-priority architectural work from proceeding.

Record any legitimate blocker in AGENTS.md, including its evidence, affected system and required resolution.

Return to the authoritative priority order immediately after resolving the blocker.

## 8. Decision rule for major rewrites

Think in terms of eliminating entire categories of unnecessary work.

Before optimizing an existing function, determine whether that function should exist in the finished Xbox implementation.

For example:

If runtime geometry decoding consumes 20 ms, investigate eliminating runtime geometry decoding entirely through offline conversion.

If CPU vertex transformation consumes 15 ms, investigate moving transformation to the NV2A.

If PS2 command traversal consumes 25 ms, eliminate the command traversal architecture through direct native rendering.

If multiplayer repeats scene preparation four times, redesign scene preparation so common work occurs once.

If texture conversion occurs during gameplay, move the conversion into the installer.

Do not spend a development cycle pursuing a 1 FPS improvement when a larger architectural replacement could eliminate the underlying workload.

Prioritize major architectural gains before fine-grained optimization.

A complete subsystem replacement is authorized whenever justified by expected performance, memory savings or removal of platform dependencies.

## 9. Native geometry

Create an offline geometry conversion pipeline.

Convert original game geometry into Xbox-native representations wherever applicable.

Investigate:

- Native vertex buffers
- Native index buffers
- Indexed triangle lists
- Triangle strips where beneficial
- Compact vertex formats
- Shared geometry
- Material grouping
- Static geometry compilation
- Mesh segmentation
- Spatial partitioning
- Precomputed bounding volumes
- Native skeletal mesh formats
- GPU-ready animation attributes
- Resident geometry resources
- Precomputed rendering metadata

Avoid runtime reconstruction of original PS2 geometry packets.

Do not transform static geometry repeatedly on the CPU.

Preserve:

- Original mesh shapes
- Texture coordinates
- Surface normals
- Vertex colors
- Material assignments
- Transparency
- Skinning weights
- Animation relationships
- Environmental effects
- Original geometry detail

## 10. Native rendering

Design a renderer specifically around the NV2A.

Use native Xbox scene data and direct GPU submission.

Investigate and implement where appropriate:

- GPU-resident resources
- Native vertex shaders
- Hardware transformation and lighting
- Native material state
- Hardware texture filtering
- Hardware blending
- Hardware depth buffering
- Native fog
- Hardware clipping
- Efficient draw submission
- Shared rendering preparation
- Resource lifetime management
- GPU synchronization
- Framebuffer management
- Visibility determination
- Frustum culling
- Portal and room visibility
- Occlusion techniques where appropriate
- Native particle rendering
- Native transparency handling
- Native decals
- Native HUD rendering
- Native environmental effects

Eliminate runtime PS2 display-list construction and command interpretation.

Avoid copying or rebuilding immutable rendering data every frame.

Avoid unnecessary CPU/GPU synchronization.

Understand hardware-specific restrictions before relying on advanced push-buffer behavior.

Verify display resolution, actual scanout dimensions, framebuffer pitch, pixel format and presentation behavior independently.

A correct internal framebuffer does not establish correct external video output.

## 11. Native animation

Replace PS2-specific animation processing with purpose-built Xbox systems.

Preserve original:

- Animation timing
- Skeletal hierarchy
- Bone relationships
- Keyframes
- Interpolation
- Animation blending
- Root motion
- Character behavior
- Weapon attachments
- Facial animation where applicable
- Gameplay-dependent animation events

Use offline conversion to simplify animation data.

Investigate:

- Compact animation tracks
- Shared animation evaluation
- Native pose calculation
- GPU skeletal transformation
- GPU lighting
- Bone palette management
- Animation visibility determination
- Efficient animation streaming

Evaluate each character's animation once per simulation update wherever behavior permits.

Do not repeat animation evaluation independently for every camera.

Do not introduce visible animation degradation to achieve performance targets.

## 12. Native textures

Convert textures into Xbox-ready formats before gameplay.

Investigate:

- DXT1
- DXT3
- DXT5
- A8R8G8B8
- R5G6B5
- A1R5G5B5
- A4R4G4B4
- Other supported NV2A texture formats
- Texture swizzling
- Mipmap generation
- Texture atlases
- Texture residency
- Texture streaming
- Shared texture allocation

Choose formats according to the actual visual requirements of each texture.

Preserve:

- Original resolution
- Color accuracy
- Alpha behavior
- Filtering
- Transparency
- Texture coordinates
- Texture wrapping
- Animated textures
- Palette-dependent effects
- HUD and font clarity

Do not apply blanket compression that introduces visible artifacts.

Account for differences between logical image dimensions, allocated texture dimensions and visible texture regions.

Eliminate unnecessary runtime texture decoding and conversion.

## 13. Native audio

Replace PS2-specific audio processing with native Xbox audio systems.

Use hardware mixing wherever appropriate.

Investigate:

- Native Xbox audio playback
- DirectSound-compatible implementations
- Xbox-supported compressed audio formats
- Offline audio conversion
- Hardware voice management
- Streaming music
- Streaming dialogue
- Sound effect residency
- Positional audio
- Environmental audio
- Hardware mixing
- Asynchronous streaming

Preserve:

- Music
- Dialogue
- Sound effects
- Playback speed
- Volume
- Loop points
- Timing
- Positional behavior
- Environmental effects
- Simultaneous playback requirements
- Cutscene synchronization

Avoid unnecessary CPU mixing, runtime decoding and repeated audio format conversion.

Audio streaming must not introduce gameplay frame-time spikes.

## 14. Native gameplay systems

Replace translated processor-dependent execution with native C++ gameplay implementations.

Preserve and reuse original platform-independent game algorithms wherever practical.

Address all applicable systems, including:

- Player movement
- Character movement
- Controller input
- Camera behavior
- Physics
- Collision detection
- AI
- Navigation
- Weapons
- Projectiles
- Damage
- Health
- Inventory
- Pickups
- Interactive objects
- Environmental destruction
- Script execution
- Mission objectives
- Level events
- Scoring
- Multiplayer rules
- Difficulty settings
- Progression
- Save data
- Unlockable content
- Menus
- Cutscenes

Do not replace complex original behavior with simplified approximations solely to make a demonstration playable.

Do not depend on emulated processor state, translated instruction dispatch or PS2 memory layouts in the finished runtime.

Maintain deterministic behavior where required.

## 15. Multiplayer architecture

Where multiplayer exists, design for the maximum supported player count from the beginning.

Share common work wherever possible:

- Simulation
- Animation evaluation
- Character preparation
- Static geometry
- Material preparation
- Lighting preparation
- Spatial queries
- Visibility preparation
- Resource management
- Audio processing

Perform only genuinely camera-dependent work separately for each viewport.

Preserve:

- Independent cameras
- Independent visibility
- Independent HUDs
- Independent player controls
- Independent weapon rendering
- Viewport-specific effects
- Correct clipping
- Correct depth behavior
- Correct aspect ratios
- Original multiplayer rules

Do not multiply the entire rendering or simulation workload by the number of players.

Use demanding multiplayer gameplay as a primary performance requirement where applicable.

## 16. Offline installer and asset conversion

Develop a Windows-hosted installer that accepts the user's original game files or disc image.

The installer must prepare a native Xbox installation.

Move expensive work out of the runtime wherever practical.

The installer should perform applicable operations including:

- Original game file extraction
- Asset identification
- Geometry conversion
- Texture conversion
- Texture swizzling
- Texture compression
- Animation conversion
- Audio conversion
- Material compilation
- Level processing
- Collision data preparation
- Spatial structure preparation
- Visibility data preparation
- Resource packaging
- Asset deduplication
- Installation validation

The installer may use significantly more processing time and memory than the Xbox runtime.

Prioritize runtime efficiency and visual fidelity over installation speed.

Use appropriate native asset formats even when they require substantial conversion work.

Design converted assets for efficient Xbox memory allocation, loading and streaming.

The finished installation must be suitable for direct deployment to an original Xbox hard drive.

Respect Xbox filesystem restrictions.

Do not modify the user's original game image.

Do not distribute original copyrighted game assets through the repository.

Do not commit original game images, extracted assets, converted proprietary assets or private development libraries.

## 17. Memory architecture

The original Xbox has only 64 MB of shared system and graphics memory.

Design the entire implementation around this limitation.

Create and maintain an explicit memory budget covering:

- Executable and runtime
- Static allocations
- Framebuffers
- Depth and stencil buffers
- GPU command buffers
- Geometry
- Textures
- Animation
- Character data
- Audio
- Gameplay state
- Collision data
- AI and navigation
- Streaming buffers
- Temporary allocations
- Thread stacks
- Kernel and system requirements
- Allocation alignment
- Fragmentation
- Safety margin

Account for peak memory usage, including level transitions and temporary overlapping allocations.

Investigate:

- Level-specific residency
- Resource sharing
- Asset deduplication
- Native compression
- Memory pools
- Streaming
- Allocation reuse
- Contiguous GPU memory requirements
- Resource lifetime management
- Asynchronous loading
- Memory fragmentation prevention

Avoid maintaining both original PS2-format assets and converted Xbox-format assets in memory unless explicitly justified.

Do not assume that fitting within an aggregate theoretical memory budget guarantees successful contiguous allocations.

## 18. Resolution and display requirements

Support native 480p and native 720p rendering where applicable.

The standard evaluation resolutions are:

- 640x480
- 1280x720

Maintain correct:

- Aspect ratios
- Camera projection
- Field of view
- HUD proportions
- Text rendering
- Viewport boundaries
- Split-screen layout
- Render target dimensions
- Framebuffer pitch
- Depth buffer dimensions
- Display controller configuration
- Scanout format
- Video synchronization

Render 720p natively when evaluating 720p performance.

Do not report an upscaled lower-resolution framebuffer as native 720p.

Do not stretch the original image indiscriminately.

Preserve appropriate visual proportions and expand the horizontal field of view where appropriate.

Apply the same frame-time requirements to both resolutions.

If hardware limitations prevent full refresh cadence, document the measured evidence and continue addressing the bottleneck. The mandatory gameplay frame rate cannot be relaxed.

## 19. Fidelity requirements

Performance improvements must preserve the original game's identity and behavior.

Preserve:

- Geometry
- Level layouts
- Textures
- Materials
- Lighting
- Shadows
- Transparency
- Reflections
- Particles
- Environmental effects
- Animation
- Character appearances
- Weapons
- Physics
- Collision
- AI
- Gameplay mechanics
- Audio
- Music
- Dialogue
- HUD
- Menus
- Cutscenes
- Controller behavior
- Game speed
- Multiplayer functionality
- Progression
- Save functionality

Do not achieve performance targets through unauthorized:

- Geometry removal
- Object removal
- Reduced enemy counts
- Reduced simulation frequency
- Reduced AI complexity
- Disabled effects
- Disabled lighting
- Disabled audio
- Reduced animation quality
- Reduced draw distance
- Simplified collision
- Removed gameplay systems
- Altered gameplay rules
- Artificially simplified test scenarios
- Hidden resolution reductions

Equivalent or superior native implementation techniques are encouraged.

Any unavoidable fidelity compromise requires explicit user approval.

## 20. Initial rewrite completion gate

The initial rewrite is considered complete enough for runtime testing only when all applicable major systems have been implemented and integrated.

Required conditions:

- Native Xbox executable builds successfully.
- Native rendering architecture is integrated.
- Native geometry pipeline is integrated.
- Native texture pipeline is integrated.
- Native animation pipeline is integrated.
- Native audio pipeline is integrated.
- Native gameplay systems are integrated.
- Required multiplayer systems are integrated.
- Original game assets can be converted and installed.
- Memory architecture has been assessed.
- Major PS2 execution dependencies have been removed.
- Hardware diagnostics are integrated.
- Known implementation blockers have been addressed.
- The intended gameplay flow is accessible through the integrated implementation.

Source inspection and static validation must support these conclusions.

Do not confuse code completion with verified functionality.

Do not declare completion based on placeholder systems, empty implementations, fabricated gameplay progression or isolated demonstrations.

Once this gate is satisfied, proceed to the authorized runtime testing phase.

## 21. Post-rewrite testing discipline

After completing the initial rewrite, perform a comprehensive integrated testing round.

Each subsequent development cycle must:

1. Review existing measurements and captured evidence.
2. Identify demonstrated problems.
3. Rank those problems by severity.
4. Determine the architectural cause.
5. Estimate the expected improvement.
6. Implement substantive fixes.
7. Include diagnostics for unresolved questions.
8. Complete all planned fixes for that cycle.
9. Build and test the integrated result.
10. Record measurements and update the authoritative priority table.

Every new runtime test build must contain concrete fixes and appropriate diagnostics.

Do not use repeated diagnostic-only builds when existing evidence already establishes the required fix.

Do not conflate known problems that can be fixed immediately with unknown problems that genuinely require additional measurements.

Do not fall into an A/B testing mindset.

Do not perform a hardware run after every individual code change.

Combine related architectural changes into meaningful development cycles.

A failed test should lead to evidence-based diagnosis and correction before another run.

## 22. Performance measurement

Measure actual distinct displayed gameplay frames.

Do not calculate performance solely from:

- CPU loop iterations
- Simulation updates
- Submitted frames
- Draw calls
- Successful presentation requests
- Repeated frames
- Vertical blank counts
- Emulator-reported speed

Track actual presentation and scanout of distinct game frames.

Record at minimum:

- Average FPS
- Average frame time
- Minimum frame time
- Maximum frame time
- Median frame time
- 95th percentile frame time
- 99th percentile frame time
- 1% low FPS
- 0.1% low FPS
- Frames exceeding the exact one-refresh budget
- Longest interval between distinct displayed gameplay frames, in milliseconds and refresh periods
- Repeated frames
- Skipped frames
- Missed refreshes
- Simulation updates
- Simulation catch-up events
- CPU subsystem timings
- GPU submission costs
- GPU synchronization waits
- Draw calls
- Triangle counts
- Visible objects
- Animation workload
- Memory consumption
- Peak memory usage
- Streaming costs
- Audio processing costs
- Audio starvation
- Allocation failures

Account for the Xbox's actual refresh rate, including 59.94 Hz operation, when evaluating refresh cadence.

Report every missed gameplay refresh as a failure. Count missed refreshes per interval from actual scanout and record the duration, including single misses. A high average cannot offset a missed refresh.

Never conceal performance spikes behind average FPS.

Report measurements by resolution, gameplay mode, player count and test scenario.

Clearly distinguish measured results from estimates.

## 23. Unified logging and crash diagnostics

Use one persistent diagnostic log file named after the game.

Example:

GameName.log

Place the log in the Xbox game's installation directory.

Use this single file for:

- Startup
- Initialization
- Hardware configuration
- Asset loading
- Memory allocation
- Graphics initialization
- Audio initialization
- Gameplay events
- Performance measurements
- Frame timings
- Rendering errors
- Resource failures
- Exceptions
- Hangs
- Shutdown
- Cleanup
- Runtime exit

Append entries to the existing log.

Do not periodically erase or overwrite previous diagnostic information during gameplay.

Clearly identify individual runs and build versions.

Flush important diagnostic events to disk as they occur.

Avoid introducing unnecessary synchronous disk writes into performance-critical gameplay.

Buffer high-frequency measurements in memory and write them in appropriate batches.

Implement appropriate crash diagnostics where supported, including:

- Exception codes
- Faulting instruction addresses
- Relevant processor registers
- Memory access violations
- Faulting memory addresses
- Current thread
- Current gameplay frame
- Current execution phase
- Last completed operation
- GPU state where safely obtainable
- Memory availability
- Stall detection
- Shutdown checkpoints

Provide a lightweight watchdog capable of identifying prolonged stalls without interfering with normal gameplay.

Do not assume a black screen is necessarily a gameplay crash, shutdown failure, GPU hang or video configuration problem.

Collect evidence sufficient to distinguish those possibilities wherever practical.

Do not suppress exceptions or interfere with debugger handling.

Recognize that a complete hardware lockup or power loss may prevent the final diagnostic entry from being written.

Screenshots and other visual or audio captures may remain separate from the unified text log.

## 24. Visual and functional verification

A successful build is not proof of functionality.

A successful boot is not proof of correct gameplay.

A high frame rate is not proof of visual correctness.

Inspect actual rendered output and compare it against available original-game reference material.

Verify applicable systems including:

- Level geometry
- Textures
- Lighting
- Character rendering
- Animation
- Weapon rendering
- Environmental effects
- HUD
- Radar
- Text
- Camera behavior
- Multiplayer views
- Audio
- Music
- Input
- Collision
- AI
- Gameplay events
- Progression
- Menus
- Cutscenes
- Loading transitions
- Returning to the dashboard

Capture native framebuffer output where useful.

Verify external display behavior independently when possible.

Do not declare visual correctness based solely on a nonempty framebuffer, draw-call counts, successful GPU submissions or performance counters.

Explicitly identify anything that has not been verified.

## 25. Hardware and emulator testing

Use original Xbox hardware when available and authorized.

Hardware measurements are authoritative for final performance evaluation.

XEMU may be used for authorized functional testing when appropriate.

Do not treat emulator performance as authoritative evidence of stock Xbox performance.

Do not access the Xbox or launch XEMU before the initial rewrite completion gate has been satisfied, except for the single authorized baseline round described earlier.

Do not reboot, interrupt or replace another project's active Xbox session without authorization.

Use only the Xbox network address, installation directory and deployment procedures authorized by the user.

Run tests sequentially.

Do not operate the user's desktop, send host keyboard or mouse input, or automate interactive application windows.

Use native game instrumentation, process-local test harnesses, terminal-based deployment tools, logs and native capture facilities.

Automated gameplay testing must execute through genuine gameplay systems.

Do not fabricate game state or bypass expensive gameplay systems to produce favorable results.

## 26. Repository and development practices

- Target the original Xbox exclusively for the game runtime.
- Do not create PC game builds.
- Do not introduce PC rendering backends.
- Host-side conversion, installation and analysis tools are permitted.
- Keep all project work inside this repository.
- Keep temporary files, caches, extracted assets, logs, builds and captures inside designated ignored repository directories.
- Do not modify other repositories.
- Preserve original game images as read-only inputs.
- Keep proprietary assets private.
- Do not commit copyrighted game data or private development libraries.
- Keep publicly distributed source and tools free of proprietary game content.
- Preserve unrelated user changes.
- Make coherent commits for completed work.
- Push each commit when remote publishing has been authorized.
- Never upload private game assets.
- Maintain Xbox-specific project documentation and branding.

## 27. Communication and progress reporting

Keep progress reports concise and useful.

Provide a rough progress meter throughout development.

Separate implementation progress from verification progress.

Use a format similar to:

| Subsystem | Implementation | Verification | Remaining work |
|---|---:|---|---|
| Geometry | 100% | Pending | Hardware validation |
| Rendering | 75% | Pending | Native material integration |
| Animation | 60% | Pending | GPU skeletal transformation |
| Textures | 100% | Pending | Hardware validation |
| Audio | 40% | Pending | Native streaming |
| Gameplay | 30% | Pending | Remaining translated systems |

Percentages must reflect defensible implementation estimates.

Do not invent precise percentages when the remaining scope is unknown.

In that situation, state that architectural investigation is ongoing.

When reporting a major change, explain briefly:

- Which measured or estimated bottleneck it addresses.
- What old architecture is being removed.
- What replaces it.
- What improvement is expected.
- What remains unverified.

Avoid excessive commentary, repeated investigations and unnecessary usage consumption.

Do not seek approval for routine implementation decisions.

Proceed autonomously within the established mandate.

Ask questions only when a genuine blocker, missing dependency, necessary authorization or material design decision requires user input.

## 28. Definition of completion

The project is complete only when the applicable requirements have been implemented and verified.

- The game runs natively on a stock 64 MB original Xbox.
- The production runtime is independent of PS2 execution architecture.
- The installer successfully converts the user's original game assets.
- The complete game is accessible.
- Gameplay behavior is preserved.
- Original visual content is preserved.
- Original audio behavior is preserved.
- Controllers function correctly.
- Multiplayer functions correctly where applicable.
- Progression and saves function correctly.
- Memory consumption remains within hardware limits.
- Performance has been measured on actual Xbox hardware.
- Both requested resolutions have been evaluated.
- Stock Xbox hardware measurements confirm one distinct gameplay frame every nominal 60 Hz refresh at both 480p and 720p across all gameplay modes, including demanding multiplayer scenarios, with zero missed gameplay refreshes or repeated gameplay frames.
- Known crashes and major rendering defects have been resolved.
- Remaining limitations are explicitly documented.

Do not declare the project complete while major systems remain placeholders or unverified.

Do not redefine completion around a smaller demonstration simply because the full objective is difficult.

## 29. Immediate assignment

Begin by completing the following tasks.

1. Read the existing repository instructions.
2. Write this mandate into AGENTS.md.
3. Inspect the complete repository architecture.
4. Identify the existing PS2Recomp implementation.
5. Identify all PS2-specific runtime dependencies.
6. Inspect the available Xbox development environment.
7. Inspect the authorized TimeSplitters reference implementation.
8. Locate existing performance measurements.
9. Determine which baseline condition applies.
10. Establish whether a baseline test is necessary.
11. Identify reusable game logic and assets.
12. Inventory every major architectural replacement.
13. Design the native Xbox implementation.
14. Establish a preliminary 64 MB memory budget.
15. Design the offline asset conversion pipeline.
16. Establish the authoritative priority table.
17. Record the priority table and architectural decisions in AGENTS.md.
18. Report the assessment and proposed rewrite strategy.

Do not begin runtime testing during this assessment unless the existing-build baseline condition applies and hardware access is authorized.

After the assessment, proceed with the full native rewrite as an ongoing goal, subject to the testing requirements above.

## 30. Standing directive

Think like an original Xbox game engine developer.

Question every inherited architectural assumption.

Determine what work the Xbox actually needs to perform, what work its hardware can perform efficiently, what work can be moved into the installer, and what work can be eliminated entirely.

Do not spend weeks incrementally optimizing an architecture that should be replaced.

Do not drift back into PS2 runtime optimization after a context reset.

Do not create unnecessary intermediate implementations.

Do not pursue minor improvements while major architectural bottlenecks remain.

Do not substitute demonstrations for integrated gameplay.

Preserve the original game while redesigning its underlying implementation for the target hardware.

The ultimate objective is a game engineered to run as though it had originally been developed for the original Xbox.

## 31. GHClassicX assessment and authoritative work order (2026-12-17)

Condition C. No Xbox game target, XBE or Xbox timing trace found in the supplied tree.
Skip the baseline. src/host/perf.* instruments the desktop build. CHANGELOG.md
describes timing fixes, not measurements on this hardware. All rankings below
are engineering estimates of risk. No milliseconds saved have been measured.
At 60000/1001 Hz a 733 MHz CPU has about 12.23 million cycles per refresh for
all threads and the OS together. GPU execution overlaps CPU work. Never sum
the rows as independent savings. A single missed refresh fails acceptance.

### Evidence and boundaries

* CMakeLists.txt:27-77,269-277,529 and .gitmodules tie the desktop game to
  generated EE C++, PS2Recomp/ps2xRuntime, SSE4.1, SDL3 and Vulkan. The local
  submodule directories lack source. Do not require them for the Xbox target.
  src/game.cpp installs address-specific hooks. 230 files under src matched
  PS2Runtime, rdram, ps2_runtime or guest.h. A native-sounding filename is
  insufficient evidence of independence. render/native_mesh.h reads guest
  transforms and gameplay/engine/note_engine.h switches through R5900Context.
* Treat guest, addresses, hooks, scheduling, PS2 memory, IOP, disc sectors,
  SPU and packet processing as reference only. The host already intercepts
  high-level Rnd objects. No evidence that VU/GIF emulation dominates this
  game. Eliminate the guest boundary rather than recreating its lower layers.
* Reference algorithms: formats/midi.cpp tempo spans, formats/dtb.cpp,
  milo, disc/crypt, custom chart/stage/lipsync, GH1 conversion, GH2X mapping,
  synth/adpcm.h and tools/{disc,inventory}.py belong on the installer side
  where practical. Extract rules from gameplay/engine, highway, streak,
  content, save, hub, ui/dta and settings. Treat scenarios and tests as
  behavioral specifications, never as Xbox timing evidence.
* Read-only ISO header and archive survey: GH1 SLUS-21224 3,167 entries
  (105 RND, 58 MIDI), GH2 SLUS-21447 1,585 (488 Milo, 73 MIDI), GH80s
  SLUS-21586 1,761 (430 Milo, 39 MIDI). These include auxiliary files.
  GH2's largest packed Milo found was 3,088,688 bytes for a single animation
  bundle. Packed sizes are not resident sizes. No 360 image seen in this
  survey. Its support remains in scope, with validation pending input.

| Priority | Subsystem | Measured or estimated cost | Architectural cause | Native replacement | Expected recovery | Status |
|---|---|---|---|---|---|---|
| 1 | Simulation, player input, timing, script dispatch | Critical CPU and RAM risk | Generated EE, callbacks and emulated address space across systems | Sample-timed chart events, native per-seat judgement, typed game state and compiled actions | Remove guest dispatch and guest RAM requirement across all rows | Start with chart event contract |
| 2 | Residency, archive access and streaming | Critical peak allocation and stall risk | Layered ARK, runtime makers and overlapping scene loads | Validated offline packs, bounded arenas and queued HDD reads | Eliminate conversion spikes and duplicate residency | Design |
| 3 | Audio and clock delivery | Critical deadline, continuous multichannel work | VGS, MOGG conversion, SPU voices and reverb | Aligned stem blocks, hardware voices where available, bounded output ring and sample cursor | Remove Vorbis and PS2 voice interpretation from play | Backend qualification pending |
| 4 | Command traversal, geometry and scene preparation | High CPU per drawable | Guest object walks, capture and host passes | Prebuilt indexed batches, shared visibility bounds and material lists | Remove packet reconstruction and immutable per-frame copies | Design |
| 5 | GPU rendering, texture bandwidth and effects | High at 720p, 3x 480p pixels | Overdraw, blending, shadows and multiple passes | NV2A depth, clipping, combiners, texture stages, ordered transparent passes and native particles | Reduce redundant shading and state changes | Design |
| 6 | Character and prop animation, vertex transforms | High per character and vertex | Guest pose data, dynamic geometry | Compact clips, evaluate once, GPU palette skinning and native face morph data | Avoid repeated pose work and CPU skinning | Design |
| 7 | Presentation, waits and synchronization | One late latch fails cadence | Queue depth and unsafe resource reuse | Bounded submissions, completion fences and scanout tracking from first integrated build | Avoid full drains and diagnose missed refreshes | Design |
| 8 | Multiplayer, cameras, visibility and highway | High if duplicated | Repeated view work, HUD and dynamic notes | One shared stage, independent player lanes, cursors, clipping and HUD | Share stage preparation and music | Design |
| 9 | Careers, menus, profiles, saves and movies | Load peaks and transition latency | Script objects, virtual card and PSS | Native state transitions, persistent versioned saves, streamed synchronized video | Bound transition peaks and remove guest services | Design |
| 10 | Collision, physics and AI | Unquantified, limited gameplay evidence | Secondary motion, stage contacts and authored actor cues | Preserve applicable constraints and cue behavior in shared simulation | Avoid speculative general physics or navigation systems | Check against authored content |

### Architecture and constraints

Build a separate Xbox source list, with no desktop game linkage. Installed
C:/nxdk/bin/nxdk-cxx targets Pentium III freestanding i386 with no exceptions.
MSYS2 Make, clang64 Clang and LLVM, CMake, nxdk-link, cxbe, cgc, vp20compiler,
kernel imports, pdclib, libc++, SDL2, USB and pbkit are present. Keep objects,
generated shaders, compiler scratch, logs and default.xbe under ignored build/.
Use the ignored !ignore_Assets_and_Testing/ directory for read-only disc inputs
and staged HDD installs. Never publish staged data.

1. Replace the dependency on guest song loading first. Compile the original
   tempo map to absolute 48 kHz sample positions without accumulating rounding.
   Retain ticks, raw note durations, simultaneous events, track identities,
   lyric and stage cues, practice markers, engine-specific HOPO and sustain
   rules and custom overrides. Keep input timestamps separate from displayed
   frame numbers. Map SDL2 controller events to calibrated sample time. Advance
   both players from the same consumed audio timeline, including practice
   speed, pause and seek epochs. Preserve GH1 and GH2 judgement differences.
   Resolve timing ties from reference behavior. No frame-based scoring.
2. Windows installer reads images without writing to them. Validate release,
   extents, ARK parts and dependencies. Normalize GH1, GH2, 80s, distinct
   360 variants and customs into namespaced IDs. Compile DTB trees, campaigns,
   stores, locale, unlocks and menu actions into typed records. Retain separate
   per-band, game, difficulty and engine progress, shared quickplay picks and
   independent themes. Keep raw and converted data off the public tree.
   Deduplicate by content and interpretation. Emit short FATX-safe numeric
   filenames, little-endian versioned offset tables, aligned chunks below
   2 GiB, checksums and peak residency reports. Validate before publishing
   a staged install. Never use a disc filename as a destination path.
3. Convert stems, effects and movie audio offline with delay, gain, channel
   routing, loop and seek metadata. Feed independently mutable stems in sync.
   C:/nxdk/lib/hal/audio.h exposes stereo 16-bit output, not a voice mixer.
   TimeSplitters src/xbox/native/audio_device.h isolates a DirectSound ABI.
   Verify legal local linkage and device cursor semantics before relying on it.
   Keep streaming and log writes off the simulation thread.
4. Convert RND/Milo geometry, material state, animated UVs, lights, cameras,
   bones and visibility bounds offline. Preserve all weights by partitioning
   into local palettes with 16-bit indices. Validate compiled vp20 instruction
   and constant use for each variant. TimeSplitters native/actor.vs.cg uses
   one indexed transform and does not establish blended skinning support.
   Use native swizzle, mip chains and DXT only where fidelity permits, preserve
   alpha and logical UV bounds. Reuse static GPU buffers across views.
5. TimeSplitters native/Makefile, geometry.cpp, display.cpp and tools/install_xbox.py
   illustrate separate shader generation, contiguous allocations, independent
   scanout checks and HDD staging. Its pb_ts_* calls require custom pbkit.
   Do not assume stock pbkit exports them. Associate completed buffer addresses
   with unique frame IDs and record actual display latches in a preallocated
   ring. Check pitch, resolution, format and refresh separately. Compare
   scanout events with simulation, input, audio and GPU timelines in GHClassicX.log.
   No hardware, emulator or deployment until sections 20 and 25 permit it.

### Preliminary peak allocation limits in MiB (stock 64 MiB)

| Allocation | MiB |
|---|---:|
| Kernel, drivers and system reserve | 6 |
| XBE, runtime, static data and thread stacks | 6 |
| Three 32-bit color surfaces and one Z24S8, including alignment | 15 |
| Push buffer, GPU bookkeeping and dynamic vertices | 2 |
| Static geometry, character meshes and indices | 6 |
| Textures, fonts, HUD and effects | 10 |
| Animation clips, skeletons and poses | 4 |
| Audio voices, effects and ring buffers | 3 |
| Charts, two players, gameplay, scripts, saves and applicable physics/AI | 2 |
| HDD stream buffers and movie staging | 3 |
| Temporary workspace and transition overlap | 2 |
| Alignment, fragmentation and safety reserve | 5 |
| Total | 64 |

At 5120 bytes per row, four 720-line surfaces need 14.0625 MiB before
alignment. At 2560 bytes per row, four 480-line surfaces need 4.6875 MiB.
Installed pbkit.c allocates three colors together with 16 KiB alignment
and a separate depth allocation. Allocate contiguous resources first, track
largest free block, and validate actual pitch and auxiliary allocations.
Retire old scene references after GPU completion before reclaiming their
arena. Overlap only within the transition allowance. Reuse stage memory for
movie playback where lifetimes permit. These are design caps, not measured
  usage or proof of fit. Gate installation reports on actual converted peaks.

### Implementation record

The 360 image (415607E7) arrived after the first survey. Priority 1 is in
progress. tools/xbox_charts.py reads all four USA ISOs and writes intermediate
GXC1 streams under the ignored staging folder. The chart index is installer
metadata. Xbox playback will consume the packed binary records directly.
The offline pass found 254 MIDI files including auxiliary tracks, with
4,388,275 events. Checked output SHA-256, record lengths, monotonic ticks,
payload bounds and tempo-derived sample positions. Largest stream 1,105,837
bytes. Share one arena across seats. xbox/chart.cpp cross-compiled with
nxdk-cxx. This is raw event timing only. Track interpretation, note judgement,
clock integration, a linked XBE and all runtime verification are outstanding.
