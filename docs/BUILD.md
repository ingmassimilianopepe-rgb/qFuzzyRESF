# Build and installation

## Matching application and plugin

qFuzzyRESF 0.8.0 targets **CloudCompare v2.14.beta4**, commit `626fc86f777a77c827b95e7e650777c6f0257ae6`, and Qt 6. The release tag is the latest published CloudCompare beta checked on 2 December 2026; stable 2.13.2 uses a different build and is not interchangeable. Use the complete bundled application and its new DLL. Do not copy the plugin into another CloudCompare installation.

Windows CI uses Visual Studio 2022 x64 and Qt 6.8.3 `msvc2022_64`. CloudCompare, qFuzzyRESF, LAS/LAZ and E57 I/O, Qt, MSVC and OpenMP runtime files are packaged together. Python dependencies are installed separately using the package's verified version list. See [Windows installation](INSTALL_WINDOWS.md).

CI artifact: `qFuzzyRESF-0.8.0-Windows-CloudCompare-2.14.beta4`. Successful artifacts are retained for 30 days. These are unsigned experimental builds. Failure diagnostics are separate artifacts and are not usable distributions.

## Source build

Requirements: CMake >=3.20, C++17 and Qt 6. On Ubuntu 24.04:

```bash
sudo apt install build-essential cmake qt6-base-dev qt6-svg-dev qt6-tools-dev qt6-tools-dev-tools libqt6opengl6-dev libgl1-mesa-dev liblaszip-dev libxerces-c-dev
git clone https://github.com/CloudCompare/CloudCompare.git
cd CloudCompare
git checkout 626fc86f777a77c827b95e7e650777c6f0257ae6
git submodule update --init --recursive --depth 1 libs/qCC_db/extern/CCCoreLib libs/qPCP libs/CCAppCommon/QDarkStyleSheet plugins/core/IO/MeshIO plugins/core/IO/qE57IO/extern/libE57Format
git clone --branch research/catalogue-semantic-20261125 https://github.com/ingmassimilianopepe-rgb/qFuzzyRESF.git plugins/private/qFuzzyRESF
# Select the updated package source commit identified in PACKAGE_MANIFEST.json.
cmake -S . -B build -DPLUGIN_STANDARD_QFUZZYRESF=ON -DQFUZZYRESF_BUILD_SMOKE_TESTS=ON -DPLUGIN_IO_QLAS=ON -DPLUGIN_IO_QE57=ON -DE57_BUILD_SHARED=OFF -DE57_BUILD_TEST=OFF -DOPTION_BUILD_CCVIEWER=OFF -DCCCORELIB_USE_TBB=OFF -DCCCORELIB_USE_CGAL=OFF -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=../dist
cmake --build build --config Release --parallel 3
cmake --install build --config Release
```

The plugin directory must be named `qFuzzyRESF`, because CloudCompare resolves its resource collection by that name. The Python engine and default catalogue are embedded in Qt resources. Editing an extracted `backend` folder does not update an already compiled DLL.

Windows additionally builds LASzip at `fa089bd8b2b4ca5631e199d257374c32a125f73f` and static Xerces-C++ 3.2.5 at `53c16411466bf90c62617831fe92ed0f41e70882`, using the MSVC dynamic runtime. CloudCompare's bundled libE57Format is at `4e4b58f8a742ebf1b6b6f2eba2fdf7ace380d18f`. `CMAKE_PREFIX_PATH` includes Qt, LASzip and Xerces. `USING_STATIC_XERCES=ON` records the static Xerces linkage. The complete procedure, runtime deployment, installer verification and failure diagnostics are in `.github/workflows/ci.yml`.

The native smoke executable loads the actual plugin and exercises the Qt-to-Python-to-IFC bridge. Its launcher also verifies real LAS/LAZ import through the packaged application. The backend test suite is a separate gate. A package manifest and exact source archive are generated only after these checks; the final Windows ZIP is uploaded only when all required job steps succeed.

## Python environment

The Windows installer finds `backend/requirements.txt` relative to its own location and creates or reuses `%LOCALAPPDATA%\qFuzzyRESF\.venv`. It prefers the verified Windows dependency set shipped with a successfully tested build. Internet is required for the initial scientific-package installation; reconstruction runs locally. Logs remain in `%LOCALAPPDATA%\qFuzzyRESF\logs`.

Linux: run `sh scripts/install_backend.sh` in the source checkout. `QFUZZYRESF_BASE_PYTHON` can select an explicit Python executable. When launching a relocated Linux build, system Qt/OpenGL/LASzip/Xerces libraries must be compatible; for example:

```bash
LD_LIBRARY_PATH="$PWD/lib/cloudcompare${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ./bin/CloudCompare
```

A native bridge check does not establish accuracy on a real building or guarantee room completeness. Independent IFC review remains part of using experimental reconstructions.
