"""Validate shipped geometry/skin cache without compiling or launching the game."""
import array
import importlib.util
import json
import math
from pathlib import Path
import struct
import unittest

ROOT = Path(__file__).resolve().parents[1]
SPEC = importlib.util.spec_from_file_location("prepare_resources", ROOT/"Tools/PrepareResourceMeshes.py")
PREPARE = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(PREPARE)


class ResourceCacheTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = (PREPARE.OUTPUT/"meshes.bin").read_bytes()
        magic, version, count, cls.vertex_count, cls.texel_count = struct.unpack_from("<8s4I", cls.data)
        assert magic == b"KADAKU3D" and version == 1
        offset = 24
        cls.models = {}
        for _ in range(count):
            values = struct.unpack_from("<64s4I6f", cls.data, offset)
            offset += 104
            name = values[0].split(b"\0")[0].decode()
            model = {"first": values[1], "count": values[2], "bones": values[3], "bounds": values[5:], "clips": {}}
            for _ in range(values[4]):
                clip, start, frames, duration = struct.unpack_from("<48sIIf", cls.data, offset)
                offset += 60
                model["clips"][clip.split(b"\0")[0].decode()] = (start, frames, duration)
            assert name not in cls.models
            cls.models[name] = model
        cls.vertex_offset = offset
        cls.palette_offset = offset + cls.vertex_count*76

    def test_cache_matches_supplied_sources(self):
        PREPARE.prepare(check=True)
        self.assertEqual(len(self.models), len(list((PREPARE.KIT/"Exports").rglob("*.glb"))) + 16)
        self.assertEqual(self.palette_offset+self.texel_count*16, len(self.data))
        first = 0
        for model in self.models.values():
            self.assertEqual(model["first"], first)
            self.assertEqual(model["count"] % 3, 0)
            first += model["count"]
        self.assertEqual(first, self.vertex_count)

    def test_repeated_road_keeps_detail_and_bounded_length(self):
        road, tile = self.models["Road_Path_12m"], self.models["Road_Path_6m"]
        self.assertEqual(road["count"], tile["count"] * 6)
        self.assertAlmostEqual(road["bounds"][5] - road["bounds"][2], 12, delta=.001)
        self.assertAlmostEqual(road["bounds"][4], tile["bounds"][4], delta=.001)

    def test_skin_and_clip_ranges(self):
        clip_count = 0
        for name, model in self.models.items():
            for clip, (first, frames, duration) in model["clips"].items():
                self.assertGreater(frames, 1, (name, clip))
                self.assertGreater(duration, 0)
                self.assertLessEqual((first+frames*model["bones"])*3, self.texel_count)
                clip_count += 1
            for i in range(model["first"], model["first"]+model["count"]):
                vertex = struct.unpack_from("<19f", self.data, self.vertex_offset+i*76)
                self.assertTrue(all(math.isfinite(x) for x in vertex), name)
                self.assertGreater(sum(n*n for n in vertex[3:6]), .98, name)
                self.assertIn(vertex[12], range(-1, 8))
                self.assertEqual(vertex[18], int(vertex[18]))
                self.assertTrue(vertex[18] == -1 or 0 <= vertex[18] < model["bones"])
        self.assertEqual(clip_count, 198)
        palette = array.array("f")
        palette.frombytes(self.data[self.palette_offset:])
        self.assertTrue(all(math.isfinite(x) for x in palette))

    def test_authored_buildings_survive_cache_regeneration(self):
        for alias, source in PREPARE.AUTHORED_PREFABS.items():
            actual, authored = self.models[alias], self.models[source]
            self.assertEqual(actual["count"], authored["count"], alias)
            self.assertEqual(actual["bounds"], authored["bounds"], alias)
            def geometry(model):
                start = self.vertex_offset + model["first"] * 76
                return self.data[start:start + model["count"] * 76]
            self.assertEqual(geometry(actual), geometry(authored), alias)
        for terrain in ("Terrain_Meadow", "Road_Path_6m", "Road_Path_12m", "Ground_Blend_Patch_8m"):
            self.assertIn(terrain, self.models)
        self.assertAlmostEqual(self.models["Terrain_Meadow"]["bounds"][3] -
                               self.models["Terrain_Meadow"]["bounds"][0], 10, delta=.001)
        self.assertAlmostEqual(self.models["Road_Path_6m"]["bounds"][3] -
                               self.models["Road_Path_6m"]["bounds"][0], 6, delta=.001)

    def test_gpu_bind_pose_matches_glb_world_bounds(self):
        # Apply the cache exactly as the vertex shader does; compare with independently
        # recorded GLB world bounds. This catches row/column, bind-space, and rig-scale errors.
        for name, model in self.models.items():
            if not model["bones"]:
                continue
            prefix = "Q" if name.startswith("Quad_") else "H"
            first, _, _ = model["clips"][prefix+("_Bind" if prefix == "Q" else "_Bind_A")]
            minimum, maximum = [float("inf")]*3, [float("-inf")]*3
            for i in range(model["first"], model["first"]+model["count"]):
                v = struct.unpack_from("<19f", self.data, self.vertex_offset+i*76)
                rows = struct.unpack_from("<12f", self.data, self.palette_offset+(first+int(v[18]))*48)
                p = [sum(rows[r*4+k]*v[k] for k in range(3))+rows[r*4+3] for r in range(3)]
                minimum = [min(a,b) for a,b in zip(minimum,p)]
                maximum = [max(a,b) for a,b in zip(maximum,p)]
            for actual, expected in zip(minimum+maximum, model["bounds"]):
                self.assertAlmostEqual(actual, expected, delta=.0001, msg=name)

    def test_role_and_action_assets_exist(self):
        for name in ("NPC_Guard", "NPC_Scout", "NPC_Medic", "NPC_Quartermaster", "NPC_Technician", "NPC_Refugee",
                     "Titus_Deathwatch", "Titus_Ultramarine", "Quad_Scavenger", "Quad_Stalker", "Quad_Siege"):
            prefix = "Q" if name.startswith("Quad_") else "H"
            clips = self.models[name]["clips"]
            for action in ("Idle", "Walk", "Run", "Turn_180", "Jump_Start", "Jump_Air", "Jump_Land"):
                self.assertIn(prefix+"_"+action, clips, name)
            self.assertIn(prefix+("_Attack_Scythe_Bite" if prefix == "Q" else "_Attack_Melee"), clips, name)
        for facility in ("Command", "Medical", "Supplies", "Workshop", "Residence", "Guide"):
            self.assertIn("Facility_"+facility, self.models)

    def test_animation_has_motion(self):
        for name in ("Titus_Deathwatch", "NPC_Refugee", "Quad_Stalker", "Quad_Siege"):
            model = self.models[name]
            first, frames, _ = model["clips"][("Q" if name.startswith("Quad_") else "H")+"_Walk"]
            size = model["bones"]*48
            start = self.palette_offset+first*48
            a = struct.unpack_from(f"<{size//4}f", self.data, start)
            b = struct.unpack_from(f"<{size//4}f", self.data, start+(frames//4)*size)
            self.assertGreater(sum(abs(x-y) for x,y in zip(a,b)), .1, name)


if __name__ == "__main__":
    unittest.main()
