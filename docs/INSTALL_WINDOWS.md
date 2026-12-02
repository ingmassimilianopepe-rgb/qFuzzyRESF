# Windows installation

qFuzzyRESF 0.8.0 contains the method 0.8 source of 25 November 2026 and a matching CloudCompare 2.14.beta4 application. This is an experimental reconstruction tool. The current CloudCompare development release is a beta; it is not the stable 2.13.2 release.

1. Extract the complete Windows ZIP into a writable folder, for example `Documents\qFuzzyRESF`. Keep `CloudCompare.exe`, `plugins`, `backend`, `scripts` and the launchers together. Do not start it inside the ZIP or copy the DLL into another CloudCompare installation.
2. Install **Python 3.12 x64** if it is not already available. Include the Python launcher when installing Python.
3. Run **INSTALL_qFuzzyRESF.cmd** beside the bundled executable. The first setup needs Internet to install scientific dependencies. It finds the requirements file relative to the extracted package, independently of the current working folder. The default environment is `%LOCALAPPDATA%\qFuzzyRESF\.venv`.
4. Run **START_qFuzzyRESF.cmd**. It checks that environment and passes its interpreter to the plugin.
5. Load a point cloud, select that cloud in the DB tree and open **Plugins → qFuzzyRESF**. Confirm that the dialog shows **0.8.0**. Choose original coordinate units, a new IFC filename and the method 0.8 catalogue profile. The bundled reference catalogue is used when the optional catalogue field is empty.
6. Generate the IFC and inspect it in an IFC viewer. The accompanying `.fuzzyresf` folder contains the reconstruction and validation reports.

The setup discovers Python through the launcher, PATH, registry and common install folders. An existing compatible environment is reused. An incompatible environment is retained under a timestamped backup name before a new one is created. The installer prints the complete `python.exe` path and stores a log under `%LOCALAPPDATA%\qFuzzyRESF\logs`.

If automatic Python discovery fails, run this from PowerShell in the extracted folder:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\scripts\install_backend.ps1 -PythonExecutable 'C:\full\path\python.exe'
```

This changes execution policy only for that process. The package does not change the machine's PowerShell policy or install packages into the global Python environment. Run **CHECK_qFuzzyRESF.cmd** to repeat the backend dependency check.

The compiled package includes native LAS/LAZ and E57 readers. The backend accepts LAS, LAZ and the XYZ64 stream exported by the plugin. Z must be vertical; preserve the source units and Global Shift/Scale. Catalogue suggestions and room boundaries remain hypotheses; missing walls, curves, multiple storeys and openings may remain incomplete. No new accuracy advantage is implied by installing the updated interface.

`PACKAGE_MANIFEST.json` records application/plugin commits, the verified dependency set and file hashes. `docs/qFuzzyRESF-0.8.0-source.zip` contains the exact tracked plugin source used to build the package. A compiled release artifact is published only after the native bridge and reader checks succeed; a source ZIP by itself is not a ready Windows plugin.
