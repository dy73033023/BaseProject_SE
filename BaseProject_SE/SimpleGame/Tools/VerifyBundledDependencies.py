"""Verify offline GLFW/GLEW/font sources without compiling or running the game."""
import hashlib
import json
from pathlib import Path
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
lock = json.loads((ROOT / "ThirdParty/dependencies.lock.json").read_text(encoding="utf-8"))
count = 0
for dependency in lock["dependencies"]:
    for relative, expected in dependency["files"].items():
        path = ROOT / "ThirdParty" / dependency["directory"] / relative
        assert path.is_file(), f"Missing vendored source: {path}"
        assert hashlib.sha256(path.read_bytes()).hexdigest() == expected, f"Modified vendored source: {path}"
        count += 1
for relative, expected in lock["font"]["files"].items():
    path = ROOT / "Assets/Fonts" / relative
    assert hashlib.sha256(path.read_bytes()).hexdigest() == expected, f"Font/license mismatch: {path}"
assert (ROOT / "Dependencies/glew.h").read_bytes() == (ROOT / "ThirdParty/glew-2.1.0/include/GL/glew.h").read_bytes()

ns = {"m": "http://schemas.microsoft.com/developer/msbuild/2003"}
props = ET.parse(ROOT / "Build/VendorSources.props")
# GLFW rejects its public-header options when building the library itself.
# Keep them in consumer headers/targets instead of inherited vendor flags.
for definitions in props.findall(".//m:PreprocessorDefinitions", ns):
    for define in definitions.text.split(";"):
        name = define.partition("=")[0]
        assert not name.startswith("GLFW_INCLUDE_") and name != "GLFW_DLL", \
            f"GLFW consumer option leaked into library compilation: {define}"
units = props.findall("m:ItemGroup/m:ClCompile", ns)
assert len(units) == 22, "Expected 21 GLFW Win32/common units and one GLEW unit"
for unit in units:
    path = ROOT / "ThirdParty" / unit.attrib["Include"].replace("$(GameVendorRoot)", "").replace("\\", "/")
    assert path.is_file(), f"Missing C translation unit: {path}"
    assert unit.find("m:PrecompiledHeader", ns).text == "NotUsing"
    assert unit.find("m:CompileAs", ns).text == "CompileAsC"
project = ET.parse(ROOT / "SimpleGame.vcxproj")
for link in project.findall(".//m:AdditionalDependencies", ns):
    assert "freeglut" not in link.text.lower() and "glew32" not in link.text.lower()
for unit in project.findall("m:ItemGroup/m:ClCompile", ns):
    assert (ROOT / unit.attrib["Include"]).is_file(), unit.attrib["Include"]

baseline = json.loads((ROOT / "Tests/QualityBaseline.json").read_text(encoding="utf-8"))
for asset in baseline["assets"]:
    assert hashlib.sha256((ROOT / asset["path"]).read_bytes()).hexdigest() == asset["sha256"], asset["path"]
print(f"Offline sources verified: {count} dependency files, 2 font/license files, 22 C units.")
print(f"GLEW header identity, project inputs and {len(baseline['assets'])} visual asset hashes verified.")
