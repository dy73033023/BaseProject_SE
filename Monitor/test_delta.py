import copy
import unittest
from delta import DeltaStream
from test_server import sample


def state():
    return {"schema_version": 1, "server_time_unix_ms": 100, "errors": [],
            "sources": [{"snapshot": sample(), "age_ms": 0, "stale": False}]}


class DeltaTests(unittest.TestCase):
    def test_stationary_entities_are_not_resent(self):
        stream = DeltaStream()
        first = stream.respond(state(), "")
        current = state()
        current["server_time_unix_ms"] += 1
        current["sources"][0]["snapshot"]["worlds"][0]["entities"][0]["position"]["x"] += .2
        current["sources"][0]["snapshot"]["sequence"] += 1
        patch = stream.respond(current, first["cursor"])
        self.assertFalse(patch["full"])
        self.assertEqual(patch["patches"][0]["sources"][0]["worlds"][0]["upsert"], [])

    def test_store_delta_pipeline(self):
        from server import Store
        store = Store([])
        value = sample()
        store.accept(value)
        first = store.changes("")
        value = copy.deepcopy(value)
        value["sequence"] += 1
        value["worlds"][0]["entities"][0]["position"]["y"] += 20
        store.accept(value)
        moved = store.changes(first["cursor"])
        self.assertFalse(moved["full"])
        self.assertEqual(moved["patches"][0]["sources"][0]["worlds"][0]["upsert"][0]["position"]["y"], 40)

    def test_movement_spawn_removal_and_session_reset(self):
        stream = DeltaStream()
        current = state()
        first = stream.respond(current, "")
        entity = current["sources"][0]["snapshot"]["worlds"][0]["entities"][0]
        entity["position"]["x"] += 10
        moved = stream.respond(current, first["cursor"])
        self.assertEqual(len(moved["patches"][0]["sources"][0]["worlds"][0]["upsert"]), 1)
        replacement = copy.deepcopy(entity)
        replacement["entity_id"] = "respawned"
        current["sources"][0]["snapshot"]["worlds"][0]["entities"] = [replacement]
        spawned = stream.respond(current, moved["cursor"])
        world = spawned["patches"][0]["sources"][0]["worlds"][0]
        self.assertEqual(world["remove"], ["npc_1"])
        self.assertEqual(world["upsert"][0]["entity_id"], "respawned")
        current["sources"][0]["snapshot"]["session_id"] = "new_session"
        reset = stream.respond(current, spawned["cursor"])
        self.assertTrue(reset["patches"][0]["sources"][0]["reset"])

    def test_expired_or_unknown_cursor_gets_full_state(self):
        stream = DeltaStream()
        current = state()
        first = stream.respond(current, "")
        for index in range(40):
            current["server_time_unix_ms"] = index + 200
            stream.respond(current, "")
        self.assertTrue(stream.respond(current, first["cursor"])["full"])
        self.assertTrue(stream.respond(current, "different_server:0")["full"])
        self.assertEqual(len(stream.history), 32)
