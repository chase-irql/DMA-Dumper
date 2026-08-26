# Third-party notices

StrataDump fetches its source dependencies while configuring the build. It
does not vendor those repositories in this source tree.

## StrataDMA

- Project: [chase-irql/StrataDMA](https://github.com/chase-irql/StrataDMA)
- Revision: `4216929c9c1bbb47880146ad676957c19c15d85e`
- License: GNU Affero General Public License, version 3

StrataDMA includes the MemProcFS headers and Windows import libraries used by
this application. Its own copyright and license notices remain authoritative.

## Dear ImGui

- Project: [ocornut/imgui](https://github.com/ocornut/imgui)
- Version: `v1.92.9b`
- License: MIT
- Copyright: Copyright (c) 2014-2026 Omar Cornut

The complete MIT license is available in Dear ImGui's `LICENSE.txt` at the
revision above.

## MemProcFS and LeechCore

- MemProcFS: [ufrisk/MemProcFS](https://github.com/ufrisk/MemProcFS), GNU
  Affero General Public License, version 3
- LeechCore: [ufrisk/LeechCore](https://github.com/ufrisk/LeechCore), GNU
  General Public License, version 3

Their runtime DLLs are not distributed in this repository. Users provide a
compatible MemProcFS runtime next to `StrataDump.exe` when running the app.
