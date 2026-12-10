# LibraryFEMTherm

C++20 static library for reading, writing, and manipulating THERM (.thmz) files. Provides data structures and serialization for thermal models, materials, boundary conditions, gases, glazing systems, and CMA data. Optional Python bindings via pybind11.

## Requirements

- CMake 3.8+
- C++20 compiler (MSVC 2022, GCC 11+, Clang 14+)
- Ninja or Visual Studio generator
- Python 3.11+ (only when building Python bindings)

## Building

### CMake presets

`CMakePresets.json` ships three configure presets. Debug or Release is chosen when building (build, test and workflow presets `<name>-debug` / `<name>-release`), not when configuring. Use `default` for C++-only builds, `local` for day-to-day development against sibling working copies of LBNL deps, and `python` to build the bindings the way the published wheel does:

| Preset | Description | Python bindings | C++ tests |
|---|---|---|---|
| `default` | C++ only. Fetches all dependencies from declared remotes. | OFF | ON |
| `local` | Development: consume sibling `../LBNLCPPCommon` and `../FileParse` working copies when present, and build the Python bindings from the same tree. | ON | ON |
| `python` | C++ with Python bindings. Fetches all dependencies from declared remotes. | ON | ON |

Missing siblings under `local` fall back to the declared remote automatically, so `local` is safe to invoke even if you don't have the LBNL siblings checked out. `local` needs a Python 3.11+ interpreter on the machine, since it builds the bindings; use `default` where there is none.

```bash
cmake --preset default
cmake --build --preset default-release --parallel
ctest --preset default-release
```

All three steps in one command, with the workflow preset of the same name:

```
cmake --workflow --preset default-release
```

Choosing Debug or Release at build time needs a multi-configuration generator, which is the default on Windows (Visual Studio). The default on Linux and macOS (Makefiles) fixes the build type at configure time: there the presets build Release, also the `-debug` ones. For a Debug build on those platforms, configure with `cmake --preset default -DCMAKE_BUILD_TYPE=Debug`.

For development, including the Python bindings:

```bash
cmake --preset local
cmake --build --preset local-release --parallel
cmake --build --preset local-release --target pylibraryfemtherm   # bindings only
ctest --preset local-release
```

The bindings module is written to `python/` (`python/Release/` with a multi-config generator such as Visual Studio).

The `python` preset is the same with every dependency fetched from its remote instead of a sibling, which is how the PyPI wheel is built; the wheel itself is produced by scikit-build-core from `pyproject.toml` and does not read this presets file.

```bash
cmake --preset python
cmake --build --preset python-release --parallel
ctest --preset python-release
```

CLion and VS Code automatically detect these presets.

### Per-machine compiler presets (`CMakeUserPresets.json`)

To use a specific compiler (`vs2022-release`, `gcc-13-debug`, `clang-18-release`, etc.), each developer maintains their own `CMakeUserPresets.json` next to `CMakePresets.json`. It is gitignored, read automatically by CMake (and CLion, VS Code, etc.), and stays on the developer's machine.

Personal presets `inherit` from one of the shipped presets (usually `local`, which gives you sibling-repo overrides for free, or `python` if you want bindings) and override whatever they want. A complete realistic example -- building with WSL Clang on a Windows machine, with CLion 2023.2+ routed through the WSL toolchain automatically:

```json
{
    "version": 6,
    "configurePresets": [
        {
            "name": "clang-release",
            "displayName": "clang (Release)",
            "inherits": "local",
            "generator": "Ninja",
            "binaryDir": "${sourceDir}/build/clang-release",
            "cacheVariables": {
                "CMAKE_C_COMPILER":   "clang",
                "CMAKE_CXX_COMPILER": "clang++",
                "CMAKE_BUILD_TYPE":   "Release"
            },
            "vendor": {
                "jetbrains.com/clion": {
                    "toolchain": "WSL"
                }
            }
        }
    ]
}
```

### Manual configuration (without presets)

```bash
cmake -G "Visual Studio 17 2022" -A x64 -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Add `-DBUILD_PYTHON_BINDINGS=ON` to include Python bindings.

## CMake options

| Option                          | Default | Description                          |
|---------------------------------|---------|--------------------------------------|
| `BUILD_PYTHON_BINDINGS`         | OFF     | Build Python bindings via pybind11   |
| `BUILD_LibraryFEMTHERM_TESTING` | ON      | Build C++ test targets               |

## Python bindings

Install from PyPI:

```bash
pip install libraryfemtherm
```

Or build from source with `BUILD_PYTHON_BINDINGS=ON` (see above).

```python
from pathlib import Path

import pylibraryfemtherm as fem

# Load a THMZ file
model = fem.thmz.read(Path("sample-sill.thmz")).model()
print(f"Polygons:   {len(model.polygons)}")
print(f"Boundaries: {len(model.boundary_conditions)}")

# Save to XML string
xml = fem.therm_model.to_string(model)

# Save to a new THMZ file
fem.therm_model.save_to_thmz(model, Path("output.thmz"))

# Work with .thmz entries directly
contents = fem.thmz.read(Path("sample.thmz")).entries([fem.thmz.MATERIALS_FILE_NAME])
db = fem.MaterialsLibrary()
db.from_string(contents[fem.thmz.MATERIALS_FILE_NAME])
```

For comprehensive Python API documentation with examples, see [doc/python.md](doc/python.md).

## Project structure

```
src/
  BCSteadyState/     # Steady-state boundary conditions
  BCTransient/       # Transient boundary conditions
  CMA/               # CMA (Component Modeling Approach) data
  Common/            # Shared utilities
  Gases/             # Gas properties and mixtures
  Materials/         # Material definitions (solid, cavity, radiation)
  THMZ/              # ThermModel, geometry, preferences, properties, zip I/O
  LibraryUtilities/  # Common helpers
  Schemas/           # XML/JSON schemas
python/
  src/               # pybind11 binding source files
  tests/             # pytest test suite
tst/
  units/             # C++ Google Test files
  products/          # Test THMZ data files
cmake/               # CMake macros and compiler config
```

## Dependencies (fetched automatically)

The dependency chart is shown on the summary page of every [CI run](https://github.com/LBNL-ETA/LibraryFEMTherm/actions). A CMake configure writes the same chart locally to `doc/DependencyChart.md`, which git ignores.

- [FileParse](https://github.com/LBNL-ETA/FileParse) - XML/JSON serialization
- [LBNLCPPCommon](https://github.com/LBNL-ETA/LBNLCPPCommon) - Common utilities
- [miniz](https://github.com/richgel999/miniz) - ZIP compression
- [pybind11](https://github.com/pybind/pybind11) v2.13.6 - Python bindings (optional)
- [Google Test](https://github.com/google/googletest) v1.13.0 - Testing (optional)
