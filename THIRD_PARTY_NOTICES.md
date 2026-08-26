# Third-party notices

StrataDump fetches its source dependencies while configuring the build. It
does not vendor those repositories in this source tree.

## StrataDMA

- Project: [chase-irql/StrataDMA](https://github.com/chase-irql/StrataDMA)
- Revision: `4216929c9c1bbb47880146ad676957c19c15d85e`
- License: GNU Affero General Public License, version 3
- Copyright: Copyright (C) 2026 choz-dev and contributors

StrataDMA includes the MemProcFS headers and Windows import libraries used by
this application. Its own copyright and license notices remain authoritative.

## Dear ImGui

- Project: [ocornut/imgui](https://github.com/ocornut/imgui)
- Version: `v1.92.9b`
- License: MIT
- Copyright: Copyright (c) 2014-2026 Omar Cornut

Dear ImGui is provided under the following terms:

> Permission is hereby granted, free of charge, to any person obtaining a copy
> of this software and associated documentation files (the "Software"), to
> deal in the Software without restriction, including without limitation the
> rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
> sell copies of the Software, and to permit persons to whom the Software is
> furnished to do so, subject to the following conditions:
>
> The above copyright notice and this permission notice shall be included in
> all copies or substantial portions of the Software.
>
> THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
> IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
> FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
> AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
> LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
> OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
> THE SOFTWARE.

## MemProcFS and LeechCore

- MemProcFS: [ufrisk/MemProcFS](https://github.com/ufrisk/MemProcFS), GNU
  Affero General Public License, version 3; VMMDLL header version 5.16.5.
  StrataDump's build copies its `info.db` beside the executable.
- LeechCore: [ufrisk/LeechCore](https://github.com/ufrisk/LeechCore), GNU
  General Public License, version 3; LeechCore header version 2.17

Both are copyright Ulf Frisk and their respective contributors. StrataDMA's
pinned source contains the corresponding headers, import libraries, and its
complete third-party notice.

Their runtime DLLs are not distributed in this repository. Users provide a
compatible MemProcFS runtime next to `StrataDump.exe` when running the app.
The complete GPL version 3 text is included at `LICENSES/GPL-3.0.txt`.
