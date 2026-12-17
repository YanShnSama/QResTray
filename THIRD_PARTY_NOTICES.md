# Third-Party Notices

QRes Tray is an independent, unofficial project. It is not affiliated with,
sponsored by, or endorsed by the original QRes author. This file explains the
third-party components and where their license texts are kept. The project's
own code is released under the MIT License; see [LICENSE](LICENSE).

## QRes

- **Original project:** QRes, by Berend Engelbrecht.
- **Copyright:** Copyright (c) 1997–2005 Berend Engelbrecht. All rights reserved.
- **How it is used:** QRes Tray's display-mode enumeration and switching core
  is a C++/Qt reimplementation based on the approach and logic in QRes,
  especially `FindReqQResMode`, `SwitchQResNT`, and `CompleteQResPars` in
  `qreslib/qreslib.c`.
- **No external program:** QRes Tray does not invoke, bundle, or ship
  `QRes.exe`, and the original QRes source tree is not part of this
  repository. Only the QRes license and attribution are retained here.
- **License:** QRes is distributed under a BSD-style license. The complete
  original license text is reproduced in [LICENSE-QRES.txt](LICENSE-QRES.txt).
  Its copyright notice, conditions, and disclaimer are retained. No use of
  the QRes name is intended to imply endorsement.
- **Rights-holder requests:** If you are a rights holder and believe this
  project infringes your rights, please open an issue in this repository or
  contact the repository owner through GitHub. After review, the disputed
  code and release artifacts will be removed promptly.

## Qt 5

QRes Tray uses Qt 5.15.2 (MSVC 2019, 64-bit), dynamically linked. The release
archive bundles Qt's unmodified shared libraries and plugins under the terms
of the GNU Lesser General Public License v3 (LGPLv3). The Qt libraries and
plugins sit in the application directory as separate DLL/plugin files and can
be replaced with compatible builds.

- Qt licensing information: <https://www.qt.io/licensing/>
- Qt source archives: <https://download.qt.io/archive/qt/5.15/5.15.2/single/>
- Full license text: [licenses/Qt-LICENSE.txt](licenses/Qt-LICENSE.txt)

QRes Tray does not modify Qt itself. The Qt translation file `qt_zh_CN.qm` is
included with the release archive for Simplified Chinese UI text.

## Microsoft Visual C++ Runtime

The prebuilt Windows package includes the x64 Visual C++ runtime DLLs
(`msvcp140*.dll`, `vcruntime140*.dll`, `concrt140.dll`, `vccorlib140.dll`)
from the Visual Studio redistributable package. They are deployed app-locally
under Microsoft's Visual Studio redistributable terms so the application can
run on a machine without a separately installed VC++ Redistributable. They are
not part of the QRes Tray source code.

## Generated files

`build/`, `dist/`, and local `qres-presets.json` files are generated locally
and ignored by Git. Prebuilt binaries belong in GitHub Releases, not in the
source repository.
