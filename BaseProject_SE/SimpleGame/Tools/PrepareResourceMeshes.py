"""Convert the supplied GLBs into a deterministic, GPU-ready shared mesh cache.

No Blender, third party modules, runtime importer, or game execution is needed.
The source kit stays untouched. Re-run explicitly when its GLBs change.
"""
from __future__ import annotations

import argparse
import bisect
import hashlib
import json
import math
from pathlib import Path
import struct

ROOT = Path(__file__).resolve().parents[1]
KIT = ROOT.parent / "Resource/LowPoly_Blender_Kit"
OUTPUT = KIT / "Runtime"
TEXTURES = ("AshSoil", "Bark", "Concrete", "Moss", "Mud", "Rust", "Stone", "Timber")
IDENTITY = [1.0 if i % 5 == 0 else 0.0 for i in range(16)]
VERTEX = struct.Struct("<19f")


def multiply(a, b):
    return [sum(a[k * 4 + row] * b[col * 4 + k] for k in range(4))
            for col in range(4) for row in range(4)]


def transform(m, p, w=1):
    return [sum(m[k * 4 + row] * p[k] for k in range(3)) + m[12 + row] * w for row in range(3)]


def matrix(t, q, s):
    x, y, z, w = q
    return [(1 - 2*y*y - 2*z*z)*s[0], (2*x*y + 2*w*z)*s[0], (2*x*z - 2*w*y)*s[0], 0,
            (2*x*y - 2*w*z)*s[1], (1 - 2*x*x - 2*z*z)*s[1], (2*y*z + 2*w*x)*s[1], 0,
            (2*x*z + 2*w*y)*s[2], (2*y*z - 2*w*x)*s[2], (1 - 2*x*x - 2*y*y)*s[2], 0,
            *t, 1]


def slerp(a, b, fraction):
    dot = sum(x*y for x, y in zip(a, b))
    if dot < 0:
        b, dot = [-x for x in b], -dot
    if dot > .9995:
        q = [x + (y-x)*fraction for x, y in zip(a, b)]
        length = math.sqrt(sum(x*x for x in q))
        return [x/length for x in q]
    angle = math.acos(max(-1, min(1, dot)))
    return [(x*math.sin((1-fraction)*angle) + y*math.sin(fraction*angle))/math.sin(angle)
            for x, y in zip(a, b)]


class Glb:
    def __init__(self, path):
        raw = path.read_bytes()
        magic, version, length = struct.unpack_from("<III", raw)
        assert magic == 0x46546C67 and version == 2 and length == len(raw), path
        size, kind = struct.unpack_from("<II", raw, 12)
        assert kind == 0x4E4F534A
        self.d = json.loads(raw[20:20+size])
        bin_size, kind = struct.unpack_from("<II", raw, 20+size)
        assert kind == 0x004E4942
        self.binary = raw[28+size:28+size+bin_size]
        self.accessors = {}
        self.parents = {child: i for i, n in enumerate(self.d["nodes"]) for child in n.get("children", [])}

    def read(self, index):
        if index in self.accessors:
            return self.accessors[index]
        a = self.d["accessors"][index]
        assert "sparse" not in a, "Sparse accessor needs an explicit converter extension"
        v = self.d["bufferViews"][a["bufferView"]]
        fmt = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}[a["componentType"]]
        width = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
        item = struct.Struct("<" + fmt*width)
        stride = v.get("byteStride", item.size)
        start = v.get("byteOffset", 0) + a.get("byteOffset", 0)
        assert start + (a["count"]-1)*stride + item.size <= v.get("byteOffset", 0) + v["byteLength"]
        result = [item.unpack_from(self.binary, start+i*stride) for i in range(a["count"])]
        assert not a.get("normalized"), "Normalized accessor needs explicit conversion"
        self.accessors[index] = result
        return result

    def globals(self, overrides=None):
        result = {}
        overrides = overrides or {}
        def resolve(index):
            if index in result:
                return result[index]
            n = self.d["nodes"][index]
            local = n.get("matrix") or matrix(overrides.get((index, "translation"), n.get("translation", [0, 0, 0])),
                overrides.get((index, "rotation"), n.get("rotation", [0, 0, 0, 1])),
                overrides.get((index, "scale"), n.get("scale", [1, 1, 1])))
            result[index] = multiply(resolve(self.parents[index]), local) if index in self.parents else local
            return result[index]
        for i in range(len(self.d["nodes"])):
            resolve(i)
        return result

    def sample(self, animation, seconds):
        overrides = {}
        for channel in animation["channels"]:
            target = channel["target"]
            sampler = animation["samplers"][channel["sampler"]]
            assert sampler.get("interpolation", "LINEAR") in ("LINEAR", "STEP")
            times = self.read(sampler["input"])
            values = self.read(sampler["output"])
            i = max(0, min(len(times)-2, bisect.bisect_right(times, (seconds,))-1))
            span = times[min(i+1, len(times)-1)][0] - times[i][0]
            f = max(0, min(1, (seconds-times[i][0])/span)) if span else 0
            if sampler.get("interpolation") == "STEP":
                f = 0
            a, b = values[i], values[min(i+1, len(values)-1)]
            overrides[target["node"], target["path"]] = slerp(a, b, f) if target["path"] == "rotation" else [x+(y-x)*f for x, y in zip(a, b)]
        return self.globals(overrides)


def normal_transform(m, n):
    # Inverse-transpose of the upper 3x3, including nonuniform GLB node scales.
    a, b, c = m[0:3], m[4:7], m[8:11]
    cross = lambda x, y: [x[1]*y[2]-x[2]*y[1], x[2]*y[0]-x[0]*y[2], x[0]*y[1]-x[1]*y[0]]
    cols = [cross(b, c), cross(c, a), cross(a, b)]
    det = sum(a[i]*cols[0][i] for i in range(3))
    assert abs(det) > 1e-8
    v = [sum(cols[k][i]*n[k] for k in range(3))/det for i in range(3)]
    length = math.sqrt(sum(x*x for x in v))
    return [x/length for x in v]


def load_model(path, palettes):
    glb = Glb(path)
    d, globals_ = glb.d, glb.globals()
    skins = d.get("skins", [])
    assert len(skins) <= 1
    # Door is static in the current gameplay. Its rig is evaluated at bind pose.
    animated = bool(skins) and path.parent.name in ("Humans", "Creatures")
    skin = skins[0] if skins else None
    inverse = glb.read(skin["inverseBindMatrices"]) if skin else []
    bind = [multiply(globals_[j], inverse[i]) for i, j in enumerate(skin["joints"])] if skin else []
    vertices, bound_positions = [], []
    for ni, node in enumerate(d["nodes"]):
        if "mesh" not in node:
            continue
        for primitive in d["meshes"][node["mesh"]]["primitives"]:
            assert primitive.get("mode", 4) == 4
            attributes = primitive["attributes"]
            positions, normals = glb.read(attributes["POSITION"]), glb.read(attributes["NORMAL"])
            uv = glb.read(attributes["TEXCOORD_0"]) if "TEXCOORD_0" in attributes else [(0, 0)]*len(positions)
            joints = glb.read(attributes["JOINTS_0"]) if "JOINTS_0" in attributes else None
            weights = glb.read(attributes["WEIGHTS_0"]) if joints else None
            material = d.get("materials", [{}])[primitive.get("material", 0)]
            pbr = material.get("pbrMetallicRoughness", {})
            color = pbr.get("baseColorFactor", [1, 1, 1, 1])
            layer = -1
            if "baseColorTexture" in pbr:
                image = d["images"][d["textures"][pbr["baseColorTexture"]["index"]]["source"]]["name"]
                layer = TEXTURES.index(image.removesuffix("_BaseColor"))
            surface = [layer, pbr.get("roughnessFactor", 1), pbr.get("metallicFactor", 1)]
            glow = material.get("emissiveFactor", [0, 0, 0])
            for (index,) in glb.read(primitive["indices"]):
                joint = -1
                m = globals_[ni]
                if joints:
                    slot = max(range(4), key=lambda s: weights[index][s])
                    assert weights[index][slot] > .999, "This cache only supports the kit's rigid, single-bone parts"
                    joint = joints[index][slot]
                    m = bind[joint]
                p, n = positions[index], normals[index]
                bound_positions.append(transform(m, p))
                if not animated:
                    p, n, joint = transform(m, p), normal_transform(m, n), -1
                vertices.append([*p, *n, *uv[index], *color, *surface, *glow, joint])
    clips = []
    if animated:
        for animation in d["animations"]:
            duration = max(glb.read(s["input"])[-1][0] for s in animation["samplers"])
            frames = max(2, round(duration*30)+1)
            first = len(palettes)//12
            for frame in range(frames):
                pose = glb.sample(animation, duration*frame/(frames-1))
                for j, inverse_bind in zip(skin["joints"], inverse):
                    m = multiply(pose[j], inverse_bind)
                    palettes.extend(m[col*4+row] for row in range(3) for col in range(4))
            clips.append((animation["name"], first, frames, duration))
    bounds = [min(p[i] for p in bound_positions) for i in range(3)] + [max(p[i] for p in bound_positions) for i in range(3)]
    return {"vertices": vertices, "bounds": bounds, "bones": len(bind) if animated else 0, "clips": clips}


def assemble(parts, models):
    vertices = []
    for name, x, y, z, yaw, scale in parts:
        m = matrix([x, y, z], [0, math.sin(yaw/2), 0, math.cos(yaw/2)], [scale]*3)
        for source in models[name]["vertices"]:
            assert source[18] == -1
            v = list(source)
            v[:3], v[3:6] = transform(m, v[:3]), normal_transform(m, v[3:6])
            vertices.append(v)
    bounds = [min(v[i] for v in vertices) for i in range(3)] + [max(v[i] for v in vertices) for i in range(3)]
    return {"vertices": vertices, "bounds": bounds, "bones": 0, "clips": []}


def prefabs(models):
    def part(name, x=0, y=0, z=0, yaw=0, scale=1):
        return name, x, y, z, yaw, scale
    for role in ("Command", "Medical", "Supplies", "Workshop", "Residence", "Guide"):
        parts = []
        for x in (-1, 1):
            for z in (-1, 1):
                parts.extend([part("Foundation_2m", x, 0, z), part("Floor_2m", x, .25, z), part("Roof_Flat_2m", x, 3.17, z)])
        for x in (-1, 1):
            parts.extend([part("Wall_Window_2m", x, .37, -2), part("Wall_Door_2m" if x == -1 else "Wall_Solid_2m", x, .37, 2)])
        for z in (-1, 1):
            for x in (-2, 2):
                parts.append(part("Wall_Window_2m", x, .37, z, math.pi/2))
        for x in (-2, 2):
            for z in (-2, 2):
                parts.append(part("Corner_Pillar", x, .25, z))
        parts.extend([part("Door_Hinged", -1, .37, 2), part("Step_1m", -1, 0, 2.6), part("Lantern", 1.6, 1.6, 2.3)])
        # Outside equipment remains readable in a fixed quarter view; the roof does not hide the service area.
        dressing = {
            "Command": [part("Table", -2.7, 0, 2.8), part("Chair", -3.1, 0, 3.7), part("Locker", 2.7, 0, 1.2), part("Crate_Wood", 2.8, 0, 2.8)],
            "Medical": [part("Bed", -2.8, 0, 2.8), part("Crate_Medical", -.4, 0, 3.1), part("Crate_Medical", .7, 0, 3.1), part("Table", 2.7, 0, 2.6), part("Mug", 2.7, .84, 2.6)],
            "Supplies": [part("Shelf", -2.7, 0, 1.6), part("Crate_Wood", -2.8, 0, 3.0), part("Crate_Wood", -2.8, .78, 3.0), part("Barrel", 2.8, 0, 3), part("Locker", 2.7, 0, 1.5)],
            "Workshop": [part("Generator", -2.9, 0, 2.8), part("Table", 2.8, 0, 2.8), part("Wrench", 2.65, .85, 2.8), part("Hammer", 3.1, .85, 2.8), part("Pipe_Tee", 2.7, 0, 0)],
            "Residence": [part("Bunk_Bed", -2.8, 0, 2.6), part("Cooking_Pot", .4, 0, 3.1), part("Chair", 1.4, 0, 3), part("Table", 2.8, 0, 2.4), part("Shovel", 2.5, 0, .2)],
            "Guide": [part("Table", -2.6, 0, 2.8), part("Chair", -.2, 0, 3.1), part("Lantern", 2.7, 0, 2.7)],
        }
        models["Facility_"+role] = assemble(parts+dressing[role], models)
    # No spacecraft is present in the kit. A powered transfer gate uses the supplied industrial parts.
    models["Transport_Gate"] = assemble([part("Foundation_2m", x, 0, z) for x in (-1, 1) for z in (-1, 1)] +
        [part("Corner_Pillar", -1.9, .25, -1.2, scale=1.25), part("Corner_Pillar", 1.9, .25, -1.2, scale=1.25),
         part("Roof_Flat_2m", -1, 3.6, -1.2), part("Roof_Flat_2m", 1, 3.6, -1.2),
         part("Generator", -3, 0, -1), part("Pipe_Elbow", 2.8, 0, -1), part("Lantern", -1.9, 2.7, -.9), part("Lantern", 1.9, 2.7, -.9)], models)
    models["Relay"] = assemble([part("Generator"), part("Pipe_Straight", 0, .8, 0), part("Lantern", 0, 1.9, 0), part("Crate_Wood", 1, 0, 0)], models)
    models["Ruin_Wall"] = assemble([part("Wall_Half_1m", -.5), part("Corner_Pillar", .5), part("Rock_Small", -.5, 0, .5), part("Fern_Small", .7, 0, -.4)], models)
    for material in ("Moss", "Mud", "AshSoil", "Stone"):
        models["Terrain_"+material] = assemble([part("Ground_"+material+"_2m", x*2, 0, z*2) for x in range(-2, 3) for z in range(-2, 3)], models)
    return models


def prepare(check=False):
    sources = sorted((KIT/"Exports").rglob("*.glb")) + sorted((KIT/"Textures").glob("*.png"))
    hashes = {str(p.relative_to(KIT)).replace("\\", "/"): hashlib.sha256(p.read_bytes()).hexdigest() for p in sources}
    stamp = hashlib.sha256((json.dumps(hashes, sort_keys=True)+Path(__file__).read_text(encoding="utf-8")).encode()).hexdigest()
    manifest_path = OUTPUT/"manifest.json"
    if check:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
        assert manifest["source_stamp"] == stamp, "Resource cache is stale. Run PrepareResourceMeshes.py."
        assert hashlib.sha256((OUTPUT/"meshes.bin").read_bytes()).hexdigest() == manifest["cache_sha256"]
        assert manifest["source_count"] == 57 and all(manifest["models"][n]["clip_count"] == 18 for n in ("NPC_Guard", "Titus_Deathwatch", "Quad_Stalker"))
        print(f'Resource cache verified: {len(manifest["models"])} meshes, {manifest["vertex_count"]} vertices')
        return
    palettes, models = [], {}
    for path in sorted((KIT/"Exports").rglob("*.glb")):
        models[path.stem] = load_model(path, palettes)
    prefabs(models)
    header, vertex_data = bytearray(), bytearray()
    manifest_models = {}
    first = 0
    for name, model in sorted(models.items()):
        count = len(model["vertices"])
        header.extend(struct.pack("<64s4I6f", name.encode(), first, count, model["bones"], len(model["clips"]), *model["bounds"]))
        for clip, start, frames, duration in model["clips"]:
            header.extend(struct.pack("<48sIIf", clip.encode(), start, frames, duration))
        for vertex in model["vertices"]:
            assert all(math.isfinite(x) for x in vertex)
            vertex_data.extend(VERTEX.pack(*vertex))
        manifest_models[name] = {"vertices": count, "bones": model["bones"], "clip_count": len(model["clips"]), "bounds": model["bounds"]}
        first += count
    cache = struct.pack("<8s4I", b"KADAKU3D", 1, len(models), first, len(palettes)//4) + header + vertex_data + struct.pack(f"<{len(palettes)}f", *palettes)
    OUTPUT.mkdir(exist_ok=True)
    (OUTPUT/"meshes.bin").write_bytes(cache)
    manifest = {"format_version": 1, "source_stamp": stamp, "source_count": 57, "source_hashes": hashes,
                "cache_sha256": hashlib.sha256(cache).hexdigest(), "vertex_count": first, "cache_bytes": len(cache),
                "texture_layers": TEXTURES, "models": manifest_models}
    manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    print(f"Prepared {len(models)} meshes, {first} vertices, {len(cache)/1048576:.1f} MiB; 198 character clips retained; door uses bind pose")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--check", action="store_true")
    prepare(parser.parse_args().check)
