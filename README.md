# qFuzzyRESF 0.8.0 — point cloud to BIM IFC

Native English C++/Qt plugin and local Python backend for **CloudCompare 2.14 beta4 / Qt 6**. This distribution integrates the **method 0.8 catalogue engine of 25 November 2026**. Geometry generation and thresholds are retained; packaging, profile defaults, version reporting and native integration tests are updated.

## Windows installation

Use the complete matching Windows x64 package produced by the build workflow after native checks pass. It contains CloudCompare, the new qFuzzyRESF DLL, the backend, reference catalogue and setup/start scripts. Do not copy its DLL into an unrelated CloudCompare/Qt installation.

1. Extract the entire ZIP into a new writable folder, for example `Documents\qFuzzyRESF_0_8`. Keep its folders together.
2. Install **Python 3.12 x64** if it is not already available.
3. Run **INSTALL_qFuzzyRESF.cmd**. The first setup needs Internet for dependencies and creates or updates `%LOCALAPPDATA%\qFuzzyRESF\.venv`. Requirements are located relative to the package, independently of the current working folder.
4. Run **START_qFuzzyRESF.cmd** and open the CloudCompare included in this package.
5. Import and select exactly one point cloud, then choose **Plugins → qFuzzyRESF: Generate BIM IFC**. The dialog must show **0.8.0**.
6. Confirm the original coordinate units, select a new IFC filename and click **Generate IFC**. The default **Catalogue 0.8: mean support** profile uses the bundled reference catalogue. An optional JSON path replaces that catalogue.
7. Review the IFC and its diagnostic folder. `CHECK_qFuzzyRESF.cmd` checks the Python environment if setup or imports fail.

The native smoke tests exercise the actual plugin → Qt dialog → XYZ64 export → Python process → validated IFC chain. Native and backend test logs are separate from the distributable package. A compiled package is published only when its required checks succeed. See [Windows installation](docs/INSTALL_WINDOWS.md) and [build instructions](docs/BUILD.md).

## Method and profiles

The default method uses a geometry-only seed, observed opposing-face proposals and extra counterface searches suggested by a typed reference catalogue. Unobserved catalogue thicknesses are recorded but are not automatically exported. Widths and IFC quantities are recomputed from the actual output geometry; physical thickness and materials remain unverified.

| Profile | Purpose |
| --- | --- |
| `experimental_catalogue_continuous` | **Default** method 0.8 with mean support |
| `experimental_catalogue_crisp` | Same catalogue candidates with a threshold control |
| `experimental_catalogue_fuzzy` | Same catalogue candidates with fuzzy minimum support |
| `geometry_only` | Geometric baseline |
| `experimental_local_continuous` | Method 0.7 opposing-face mean control |
| `experimental_local_fuzzy` | Method 0.7 opposing-face minimum control |
| `monotone` | Legacy weighted-membership baseline |
| `evidence` | Legacy expert evidence support |
| `relational` | Legacy constrained relational hypotheses |

Mean support is the default. The fuzzy minimum is available as an experimental comparison: a geometric accuracy benefit has **not** been demonstrated by the controlled development experiments. No trained real-data classifier is supplied. The 0.6 geometric seed, 0.7 local and 0.8 catalogue method identifiers remain distinct from the **0.8.0 packaged tool version**.

The bundled `MetricHandbook1999_examples` catalogue is a general dimensional reference, not an as-built specification, a regulation or a material measurement. It contains UNKNOWN and wall examples at 241 and 280 mm. Family hypotheses do not certify layers or physical construction. See [catalogue generation](docs/CATALOGUE_ENGINE.md), [catalogue contract](docs/CATALOGUE_SEMANTICS.md) and [local refinement](docs/LOCAL_REFINEMENT.md).

## Input and output

CloudCompare can import supported clouds; the plugin exports the selected cloud as global-coordinate XYZ64. The backend also reads LAS and LAZ directly. Z must be vertical and the main supported interior level remains constrained to local dominant axes. Rooms are provisional. Multiple-storey spaces, curved-room reconstruction, doors/windows, stairs and complete global envelope closure remain unresolved.

Processing stays on the computer. Global Shift/Scale is restored once and coordinate units are explicit. Temporary XYZ64 requires approximately 24 bytes per input point. The default voxel budget is 3 million; raising it increases memory use. Existing outputs are never overwritten, cancellation stops the child process, and failed validation does not publish an incomplete IFC.

`name.ifc` contains IFC4 parametric sweeps and Boolean geometry. `name.fuzzyresf` contains `audit.json`, `inference.json`, `validation.json` and `summary.json`; catalogue profiles also retain the catalogue bytes and provenance. The files record source and output hashes, method/tool versions, unit/frame handling, decisions and limits. A reference IFC is never an inference input. Valid individual solids do not prove a complete building or correct room semantics.

## Command line

```bash
python backend/run_pipeline.py --version
python backend/run_pipeline.py --check
python backend/run_pipeline.py --input building.las --output building.ifc
python backend/run_pipeline.py --input building.las --output mean.ifc --profile experimental_catalogue_continuous --catalogue custom.json
python backend/run_pipeline.py --input building.las --output minimum.ifc --profile experimental_catalogue_fuzzy
```

Unified mode is the default; `interior` and `exterior` remain explicit legacy CLI compatibility modes. A catalogue path with a non-catalogue profile is rejected. Parameters and decision rules were not tuned to a reference model as part of this packaging update.

## Reproducibility and licence

The method engine originates at commit `209ae1925d965b2525c9cb2ef6b30ce5db43bb2a`. The package build pins CloudCompare and Qt, records component versions and includes its source. See [validation](docs/VALIDATION.md) and [research scope](docs/RESEARCH_DIRECTION.md). Synthetic native tests verify software integration; they are not independent-building accuracy experiments.

Massimiliano Pepe and Donato Palumbo — Department of Engineering and Geology, “G. d’Annunzio” University of Chieti-Pescara. Contact: massimiliano.pepe@unich.it.

GPL-3.0-or-later: [LICENSE](LICENSE). Dependencies retain their own licences. User point clouds and reference BIMs are not included.
