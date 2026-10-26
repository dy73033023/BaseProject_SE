import copy
import json
from pathlib import Path
import tempfile
import threading
import time
import unittest
from urllib.request import Request, urlopen
from urllib.error import HTTPError
from http.server import ThreadingHTTPServer
from server import Store, Handler, validate


def sample():
    return {"schema_version": 1, "type": "world_snapshot", "source_id": "test_project",
            "session_id": "run_1", "sequence": 1, "captured_at_unix_ms": int(time.time() * 1000),
            "worlds": [{"world_id": "world_a", "name": "검사용 월드", "loaded": True,
                        "active": True, "state": "playing", "towns": [{"town_id": "town_a", "name": "마을"}],
                        "entities": [{"entity_id": "npc_1", "town_id": "town_a", "name": "검사용 NPC",
                                      "kind": "npc", "state": "idle", "health": 80, "max_health": 100,
                                      "position": {"x": 10, "y": 20}}]}]}


class MonitorTests(unittest.TestCase):
    def test_village_atmosphere(self):
        value = sample()
        value["worlds"][0]["towns"][0]["atmosphere"] = {
            "theme": "군사 요새", "mood": "tense", "population": 20,
            "active": 8, "support_ready": 4, "nearby_monsters": 10}
        self.assertIs(validate(value), value)
        changed = copy.deepcopy(value)
        changed["worlds"][0]["towns"][0]["atmosphere"]["population"] = -1
        with self.assertRaises(ValueError):
            validate(changed)

    def test_village_and_battle_metadata(self):
        value = sample()
        world = value["worlds"][0]
        world.update(world_kind="village", residents_simulating=True, wave=0)
        world["entities"][0]["workplace"] = "의무소"
        self.assertIs(validate(value), value)
        for field, invalid in (("world_kind", "unknown"), ("residents_simulating", 1), ("wave", -1)):
            changed = copy.deepcopy(value)
            changed["worlds"][0][field] = invalid
            with self.assertRaises(ValueError):
                validate(changed)

    def test_npc_metadata(self):
        value = sample()
        npc = value["worlds"][0]["entities"][0]
        npc.update(role="medic", home_town_id="town_a", ai_tier="active",
                   threatened=False, service_ready_in_seconds=30)
        self.assertIs(validate(value), value)
        for field, invalid in (("home_town_id", "missing"), ("ai_tier", "unknown"),
                               ("threatened", "false"), ("service_ready_in_seconds", -1),
                               ("service_ready_in_seconds", float("nan")), ("role", "")):
            changed = copy.deepcopy(value)
            changed["worlds"][0]["entities"][0][field] = invalid
            with self.assertRaises(ValueError):
                validate(changed)

    def test_snapshot_replaces_old_entities(self):
        store = Store([])
        first = sample()
        self.assertTrue(store.accept(first))
        self.assertFalse(store.accept(first))
        second = copy.deepcopy(first)
        second["sequence"] = 2
        second["worlds"][0]["entities"] = []
        self.assertTrue(store.accept(second))
        self.assertFalse(store.accept(first))
        self.assertEqual(store.read()["sources"][0]["snapshot"]["worlds"][0]["entities"], [])

    def test_stale_and_restart(self):
        store = Store([])
        value = sample()
        value["captured_at_unix_ms"] -= 10000
        store.accept(value)
        self.assertTrue(store.read()["sources"][0]["stale"])
        value = copy.deepcopy(value)
        value.update(session_id="run_2", captured_at_unix_ms=int(time.time() * 1000))
        self.assertTrue(store.accept(value))
        self.assertFalse(store.read()["sources"][0]["stale"])

    def test_multiple_sources_and_world_transfer(self):
        store = Store([])
        value = sample()
        store.accept(value)
        other = copy.deepcopy(value)
        other["source_id"] = "another_project"
        store.accept(other)
        self.assertEqual(len(store.read()["sources"]), 2)
        moved = copy.deepcopy(value)
        moved["sequence"] = 2
        world = copy.deepcopy(moved["worlds"][0])
        world["world_id"] = "world_b"
        moved["worlds"][0]["entities"] = []
        moved["worlds"].append(world)
        store.accept(moved)
        self.assertEqual(sum(len(w["entities"]) for w in store.sources["test_project"]["snapshot"]["worlds"]), 1)

    def test_invalid_messages(self):
        for change in (lambda m: m.update(schema_version=2),
                       lambda m: m["worlds"][0]["entities"][0].update(health=float("nan")),
                       lambda m: m["worlds"][0]["entities"][0].update(town_id="missing"),
                       lambda m: m["worlds"][0].update(loaded=False),
                       lambda m: m["worlds"].append(copy.deepcopy(m["worlds"][0]))):
            value = sample()
            change(value)
            with self.assertRaises(ValueError):
                validate(value)

    def test_partial_file_preserves_last_value(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "state.json"
            store = Store([path])
            path.write_text(json.dumps(sample()), encoding="utf-8")
            self.assertEqual(len(store.read()["sources"]), 1)
            path.write_text("{", encoding="utf-8")
            self.assertEqual(len(store.read()["sources"]), 1)
            self.assertTrue(store.read()["errors"])

    def test_http_receiver_and_origin(self):
        server = ThreadingHTTPServer(("127.0.0.1", 0), Handler)
        server.store = Store([])
        thread = threading.Thread(target=server.serve_forever, daemon=True)
        thread.start()
        base = f"http://127.0.0.1:{server.server_port}"
        try:
            request = Request(base + "/api/snapshot", json.dumps(sample()).encode(), {"Content-Type": "application/json"})
            with urlopen(request, timeout=3) as result:
                self.assertTrue(json.load(result)["accepted"])
            with urlopen(base + "/api/state", timeout=3) as result:
                self.assertEqual(len(json.load(result)["sources"]), 1)
            with self.assertRaises(HTTPError) as denied:
                urlopen(Request(base + "/api/state", headers={"Origin": "https://external.invalid"}), timeout=3)
            self.assertEqual(denied.exception.code, 403)
        finally:
            server.shutdown()
            server.server_close()
            thread.join()


if __name__ == "__main__":
    unittest.main()
