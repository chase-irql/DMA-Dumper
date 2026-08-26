# StrataDump

StrataDump is a focused Windows desktop utility for exploring processes and
dumping loaded PE modules through
[StrataDMA](https://github.com/chase-irql/StrataDMA). It keeps DMA work on one
serialized background thread while the native Win32/DirectX 11 interface stays
responsive.

Use StrataDump only on systems and processes you are authorized to inspect.

## Features

- Lists live processes reported by MemProcFS, with PID, session, and
  architecture.
- Attaches to the selected PID and lists its loaded modules.
- Searches both process and module lists without blocking the render loop.
- Reconstructs PE32 and PE32+ module images with StrataDMA's built-in dumper.
- Revalidates a module immediately before dumping to catch stale or unloaded
  entries.
- Shows actionable loading, empty, success, failure, and missing-runtime
  states in a responsive minimal interface.

## Requirements

- Windows 10 or later, x64
- Visual Studio 2022 with the Desktop development with C++ workload
- CMake 3.24 or newer and Git
- Authorized DMA hardware supported by MemProcFS
- Matching `vmm.dll` and `leechcore.dll` runtime files beside
  `StrataDump.exe`

The dependency is pinned to StrataDMA commit
`4216929c9c1bbb47880146ad676957c19c15d85e`, which uses the MemProcFS 5.16
line. A matching official Windows bundle is
[MemProcFS 5.16.14 win-x64](https://github.com/ufrisk/MemProcFS/releases/download/v5.16/MemProcFS_files_and_binaries_v5.16.14-win_x64-20260211.zip).
Keep the MemProcFS runtime, device plugins, and drivers from the same release.

Runtime DLLs are intentionally not committed to this repository. Review their
licenses and corresponding-source obligations before redistributing them.

## Build

```powershell
git clone https://github.com/chase-irql/DMA-Dumper.git
cd DMA-Dumper
cmake --preset windows-msvc
cmake --build --preset windows-msvc-release
ctest --preset windows-msvc-release
```

CMake downloads the pinned StrataDMA and Dear ImGui sources during configure.
The Release executable is generated at
`build/windows-msvc/Release/StrataDump.exe`.

Copy `vmm.dll` and `leechcore.dll` from the matching MemProcFS package beside
the executable. `info.db` is copied automatically at build time; it is not
required for basic process enumeration, module enumeration, or dumping.

## Usage

1. Start `StrataDump.exe` on the acquisition computer.
2. Wait for the DMA backend to initialize, then select a running process.
3. Select one of its loaded modules.
4. Choose **Dump module**, select an output path, and wait for confirmation.

Refresh the process or module list when the target changes. Standard attach
errors are surfaced directly; StrataDump does not silently mutate CR3 or invoke
StrataDMA's recovery features.

## Dump format and limitations

The result is a reconstructed linear memory image, not the original file from
disk. StrataDMA maps section raw offsets to their virtual addresses, clears the
bound-import directory, and performs best-effort IAT repair. Unreadable pages
may be zero-filled. Original signatures, checksums, raw padding, and disk layout
are not restored.

Module enumeration reflects the Windows loader map reported by MemProcFS; it
does not discover arbitrary hidden or manually mapped executable regions.

## License

StrataDump is licensed under
[GNU AGPL-3.0-or-later](LICENSE). See
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for StrataDMA, Dear ImGui,
MemProcFS, and LeechCore attribution.
