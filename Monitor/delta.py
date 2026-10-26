"""Bounded, cursor-based entity deltas for local monitoring clients."""
from collections import deque
import copy
import uuid


class DeltaStream:
    def __init__(self):
        self.epoch = uuid.uuid4().hex
        self.revision = 0
        self.state = None
        self.history = deque(maxlen=32)

    @property
    def cursor(self):
        return f"{self.epoch}:{self.revision}"

    @staticmethod
    def normalized(state):
        result = copy.deepcopy(state)
        for source in result["sources"]:
            for world in source["snapshot"]["worlds"]:
                for entity in world["entities"]:
                    # One world unit is below a pixel at the quarter-view scale.
                    entity["position"] = {axis: round(value) for axis, value in entity["position"].items()}
        return result

    @staticmethod
    def patch(before, after):
        old_sources = {s["snapshot"]["source_id"]: s for s in before["sources"]}
        current_ids = {s["snapshot"]["source_id"] for s in after["sources"]}
        result = {"server_time_unix_ms": after["server_time_unix_ms"], "errors": after["errors"],
                  "remove_sources": list(old_sources.keys() - current_ids), "sources": []}
        for source in after["sources"]:
            snapshot = source["snapshot"]
            identity = snapshot["source_id"]
            old = old_sources.get(identity)
            reset = old is None or old["snapshot"]["session_id"] != snapshot["session_id"]
            old_worlds = {} if reset else {w["world_id"]: w for w in old["snapshot"]["worlds"]}
            meta = {k: v for k, v in source.items() if k != "snapshot"}
            meta["snapshot"] = {k: v for k, v in snapshot.items() if k != "worlds"}
            item = {"source_id": identity, "reset": reset, "meta": meta, "worlds": [],
                    "remove_worlds": list(old_worlds.keys() - {w["world_id"] for w in snapshot["worlds"]})}
            for world in snapshot["worlds"]:
                previous = old_worlds.get(world["world_id"], {})
                entities = {e["entity_id"]: e for e in previous.get("entities", [])}
                ids = {e["entity_id"] for e in world["entities"]}
                item["worlds"].append({"world_id": world["world_id"],
                    "meta": {k: v for k, v in world.items() if k != "entities"},
                    "upsert": [e for e in world["entities"] if entities.get(e["entity_id"]) != e],
                    "remove": list(entities.keys() - ids)})
            result["sources"].append(item)
        return result

    def respond(self, state, cursor):
        current = self.normalized(state)
        if self.state is None:
            self.state = current
            self.revision += 1
        elif current != self.state:
            previous = self.cursor
            patch = self.patch(self.state, current)
            self.state = current
            self.revision += 1
            self.history.append((previous, patch))
        if cursor == self.cursor:
            return {"cursor": self.cursor, "full": False, "patches": []}
        history = list(self.history)
        for index, (previous, _) in enumerate(history):
            if previous == cursor:
                return {"cursor": self.cursor, "full": False, "patches": [p for _, p in history[index:]]}
        return {"cursor": self.cursor, "full": True, "state": self.state}
