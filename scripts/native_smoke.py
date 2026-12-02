"""Run actual native/Qt/Python and packaged LAS/LAZ tests with durable diagnostics."""
import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import time


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def execute(command, env, root, name, timeout):
    started = time.monotonic()
    try:
        run = subprocess.run(command, env=env, capture_output=True, timeout=timeout)
        stdout, stderr = run.stdout, run.stderr
        result = {"command": command, "returncode": run.returncode, "timed_out": False}
    except subprocess.TimeoutExpired as error:
        stdout, stderr = error.stdout or b"", error.stderr or b""
        result = {"command": command, "returncode": None, "timed_out": True}
    (root / f"{name}.stdout.log").write_bytes(stdout)
    (root / f"{name}.stderr.log").write_bytes(stderr)
    print(stdout.decode("utf-8", errors="replace"), end="", flush=True)
    print(stderr.decode("utf-8", errors="replace"), end="", file=sys.stderr, flush=True)
    result.update(runtime_s=time.monotonic() - started,
                  stdout_log=str(root / f"{name}.stdout.log"), stderr_log=str(root / f"{name}.stderr.log"))
    write_json(root / f"{name}.json", result)
    return result


def required_file(folder, name):
    matches = sorted(folder.rglob(name))
    if not matches:
        raise FileNotFoundError(f"Missing {name} under {folder}")
    return next((p for p in matches if "Release" in p.parts), matches[0]).resolve()


def verify_catalogue_ifc(native):
    import ifcopenshell
    import ifcopenshell.util.element
    jobs = native["jobs"]
    if {j["profile"] for j in jobs} != {"geometry_only", "relational", "experimental_catalogue_continuous", "evidence"}:
        raise AssertionError("Native report did not run all required profile bridges")
    job = next(j for j in jobs if j["profile"] == "experimental_catalogue_continuous")
    model = ifcopenshell.open(job["output"])
    walls = model.by_type("IfcWall")
    if len(walls) != 5 or model.by_type("IfcDoor") or model.by_type("IfcWindow"):
        raise AssertionError("Catalogue bridge published unexpected fixture objects")
    digest = job["summary"]["catalogue_source"]["sha256"]
    for wall in walls:
        props = ifcopenshell.util.element.get_psets(wall)["ScanToBIM_Evidence"]
        if not (props["PhysicalThicknessStatus"] == "UNKNOWN_UNVERIFIED"
                and props["PhysicalMeasurement"] is False and props["MaterialCompositionStatus"] == "UNKNOWN"
                and props["CatalogueSourceSHA256"] == digest and props["FamilyHypothesis"]):
            raise AssertionError(f"Catalogue IFC provenance or uncertainty mismatch: {wall.GlobalId}")
        if abs(props["GeometricProfileWidth_m"] - props["Thickness_m"]) > 1e-9:
            raise AssertionError(f"Catalogue IFC width metadata mismatch: {wall.GlobalId}")
    return {"passed": True, "walls_checked": len(walls), "schema": model.schema,
            "physical_thickness_status": "UNKNOWN_UNVERIFIED", "catalogue_sha256": digest}


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("dist", type=Path)
    parser.add_argument("--report-dir", type=Path,
                        default=Path(os.environ.get("QFUZZYRESF_SMOKE_ARTIFACTS", "native-smoke-artifacts")))
    args = parser.parse_args(argv)
    root = args.report_dir.resolve()
    root.mkdir(parents=True, exist_ok=True)
    result = {"passed": False, "platform": sys.platform, "python": sys.executable, "checks": {}}
    try:
        import laspy
        import numpy as np
        windows = sys.platform == "win32"
        exe = required_file(args.build, "qFuzzyRESF_smoke.exe" if windows else "qFuzzyRESF_smoke")
        plugin = required_file(args.dist, "qFuzzyRESF.dll" if windows else "libqFuzzyRESF.so")
        app = required_file(args.dist, "CloudCompare.exe" if windows else "CloudCompare")
        env = dict(os.environ)
        env["PYTHONUTF8"] = "1"
        env["PYTHONUNBUFFERED"] = "1"
        if windows:
            env["PATH"] = str(app.parent) + os.pathsep + env.get("PATH", "")
        bridge_dir = Path(tempfile.mkdtemp(prefix="bridge-", dir=root))
        # Four independently bounded 180 s native jobs plus startup/fixtures.
        native = execute([str(exe), str(plugin), sys.executable, str(bridge_dir)], env, root, "native_bridge", 900)
        result["checks"]["native_bridge"] = native
        result["bridge_directory"] = str(bridge_dir)
        if native["timed_out"] or native["returncode"] != 0:
            raise RuntimeError("Native Qt-to-IFC bridge failed; see preserved native_bridge logs")
        report = json.loads((bridge_dir / "native_report.json").read_text(encoding="utf-8"))
        result["checks"]["catalogue_ifc"] = verify_catalogue_ifc(report)
        io_root = Path(tempfile.mkdtemp(prefix="las-io-", dir=root))
        cloud = laspy.create(point_format=3, file_version="1.2")
        cloud.x = np.linspace(0, 5, 100)
        cloud.y = np.sin(cloud.x)
        cloud.z = np.cos(cloud.x)
        for ext in ("las", "laz"):
            source, target = io_root / f"scan.{ext}", io_root / f"imported_{ext}.bin"
            cloud.write(source)
            check = execute([str(app), "-SILENT", "-AUTO_SAVE", "OFF", "-O", str(source), "-C_EXPORT_FMT", "BIN", "-SAVE_CLOUDS", "FILE", str(target)], env, root, f"import_{ext}", 90)
            check.update(published_bin=str(target), published_bytes=target.stat().st_size if target.exists() else 0)
            result["checks"][f"import_{ext}"] = check
            if check["timed_out"] or check["returncode"] != 0 or check["published_bytes"] == 0:
                raise RuntimeError(f"Packaged CloudCompare failed real {ext.upper()} import")
        # Use the packaged qE57 I/O plugin to write and then read a real E57.
        # No mock reader or synthetic 'pass' is substituted when the plugin is absent.
        e57 = io_root / "scan.e57"
        e57_bin = io_root / "imported_e57.bin"
        for name, command, target in [
            ("export_e57", [str(app), "-SILENT", "-AUTO_SAVE", "OFF", "-O", str(io_root / "scan.las"),
                            "-C_EXPORT_FMT", "E57", "-SAVE_CLOUDS", "FILE", str(e57)], e57),
            ("import_e57", [str(app), "-SILENT", "-AUTO_SAVE", "OFF", "-O", str(e57),
                            "-C_EXPORT_FMT", "BIN", "-SAVE_CLOUDS", "FILE", str(e57_bin)], e57_bin),
        ]:
            check = execute(command, env, root, name, 90)
            check.update(published_file=str(target), published_bytes=target.stat().st_size if target.exists() else 0)
            result["checks"][name] = check
            if check["timed_out"] or check["returncode"] != 0 or check["published_bytes"] == 0:
                raise RuntimeError(f"Packaged CloudCompare failed real E57 round trip at {name}")
        result["passed"] = True
        print("Native catalogue/legacy bridges and packaged LAS/LAZ/E57 I/O passed.", flush=True)
        return 0
    except Exception as error:
        result["error"] = f"{type(error).__name__}: {error}"
        print(result["error"], file=sys.stderr, flush=True)
        return 1
    finally:
        write_json(root / "report.json", result)


if __name__ == "__main__":
    raise SystemExit(main())
