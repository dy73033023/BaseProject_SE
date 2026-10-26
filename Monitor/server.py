"""Local-only JSON monitoring bridge. Python 3.9+, standard library only."""
import argparse
import json
import math
from pathlib import Path
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import webbrowser
from urllib.parse import parse_qs, urlsplit
from delta import DeltaStream

ROOT = Path(__file__).resolve().parent
LIMIT = 2 * 1024 * 1024


def validate(message):
    def text(value):
        if not isinstance(value, str) or not value or len(value) > 256:
            raise ValueError("Expected nonempty string (max 256 characters)")

    def number(value):
        if isinstance(value, bool) or not isinstance(value, (float, int)) or not math.isfinite(value):
            raise ValueError("Expected finite number")

    if not isinstance(message, dict) or message.get("schema_version") != 1 or message.get("type") != "world_snapshot":
        raise ValueError("Expected schema_version=1, type=world_snapshot")
    for field in ("source_id", "session_id"):
        text(message.get(field))
    for field in ("sequence", "captured_at_unix_ms"):
        number(message.get(field))
        if type(message[field]) is not int or message[field] < 0:
            raise ValueError("Negative sequence or timestamp")
    worlds = message.get("worlds")
    if not isinstance(worlds, list) or len(worlds) > 32:
        raise ValueError("Expected worlds array (max 32)")
    world_ids = set()
    total = 0
    for world in worlds:
        if not isinstance(world, dict):
            raise ValueError("Expected world object")
        for field in ("world_id", "name", "state"):
            text(world.get(field))
        if world["world_id"] in world_ids:
            raise ValueError("Duplicate world_id")
        world_ids.add(world["world_id"])
        if "world_kind" in world and world["world_kind"] not in ("village", "battlefield"):
            raise ValueError("Invalid world kind")
        if "residents_simulating" in world and type(world["residents_simulating"]) is not bool:
            raise ValueError("Invalid resident simulation flag")
        if "wave" in world and (type(world["wave"]) is not int or world["wave"] < 0):
            raise ValueError("Invalid wave index")
        if type(world.get("loaded")) is not bool or type(world.get("active")) is not bool:
            raise ValueError("Expected loaded/active booleans")
        towns, entities = world.get("towns"), world.get("entities")
        if not isinstance(towns, list) or len(towns) > 128 or not isinstance(entities, list):
            raise ValueError("Invalid towns/entities arrays")
        total += len(entities)
        if total > 10000:
            raise ValueError("Entity limit exceeded")
        if not world["loaded"] and (entities or world["active"]):
            raise ValueError("Unloaded world cannot have entities or be active")
        town_ids, entity_ids = set(), set()
        if "activities" in world:
            activity = world["activities"]
            if not isinstance(activity, dict) or type(activity.get("finished")) is not bool:
                raise ValueError("Invalid activities object")
            for field in ("credits", "salvage"):
                if type(activity.get(field)) is not int or activity[field] < 0:
                    raise ValueError("Invalid inventory count")
            contracts = activity.get("contracts")
            if not isinstance(contracts, list) or len(contracts) > 32:
                raise ValueError("Invalid contracts array")
            ids = set()
            for contract in contracts:
                if not isinstance(contract, dict) or type(contract.get("id")) is not int:
                    raise ValueError("Invalid contract")
                if contract["id"] in ids or contract["id"] < 0:
                    raise ValueError("Duplicate/invalid contract id")
                ids.add(contract["id"])
                text(contract.get("name"))
                if contract.get("state") not in ("available", "active", "ready", "claimed"):
                    raise ValueError("Invalid contract state")
                for field in ("progress", "required"):
                    if type(contract.get(field)) is not int:
                        raise ValueError("Invalid contract count")
                if not 0 <= contract["progress"] <= contract["required"] or contract["required"] <= 0:
                    raise ValueError("Invalid contract progress")
        for town in towns:
            if not isinstance(town, dict):
                raise ValueError("Expected town object")
            text(town.get("town_id"))
            text(town.get("name"))
            if "atmosphere" in town:
                atmosphere = town["atmosphere"]
                if not isinstance(atmosphere, dict) or atmosphere.get("mood") not in ("calm", "busy", "tense"):
                    raise ValueError("Invalid atmosphere")
                text(atmosphere.get("theme"))
                for field in ("population", "active", "support_ready", "nearby_monsters"):
                    if type(atmosphere.get(field)) is not int or atmosphere[field] < 0:
                        raise ValueError("Invalid atmosphere count")
                if atmosphere["active"] > atmosphere["population"] or atmosphere["support_ready"] > atmosphere["population"]:
                    raise ValueError("Atmosphere population mismatch")
            if town["town_id"] in town_ids:
                raise ValueError("Duplicate town_id")
            town_ids.add(town["town_id"])
        for entity in entities:
            if not isinstance(entity, dict):
                raise ValueError("Expected entity object")
            for field in ("entity_id", "town_id", "name", "state"):
                text(entity.get(field))
            if entity["entity_id"] in entity_ids or entity["town_id"] not in town_ids:
                raise ValueError("Duplicate entity or unknown town")
            entity_ids.add(entity["entity_id"])
            if entity.get("kind") not in ("npc", "monster", "player"):
                raise ValueError("Unknown entity kind")
            for field in ("health", "max_health"):
                number(entity.get(field))
            if not 0 <= entity["health"] <= entity["max_health"] or entity["max_health"] <= 0:
                raise ValueError("Invalid health range")
            position = entity.get("position")
            if not isinstance(position, dict):
                raise ValueError("Expected position")
            number(position.get("x"))
            number(position.get("y"))
            if "role" in entity:
                text(entity["role"])
            if "workplace" in entity:
                text(entity["workplace"])
            if "home_town_id" in entity:
                text(entity["home_town_id"])
                if entity["home_town_id"] not in town_ids:
                    raise ValueError("Unknown NPC home town")
            if "ai_tier" in entity and entity["ai_tier"] not in ("active", "distant"):
                raise ValueError("Invalid NPC AI tier")
            if "threatened" in entity and type(entity["threatened"]) is not bool:
                raise ValueError("Expected threatened boolean")
            if "service_ready_in_seconds" in entity:
                number(entity["service_ready_in_seconds"])
                if entity["service_ready_in_seconds"] < 0:
                    raise ValueError("Negative NPC service cooldown")
    return message


class Store:
    def __init__(self, paths):
        self.paths = paths
        self.sources = {}
        self.errors = {}
        self.lock = threading.Lock()
        self.read_lock = threading.Lock()
        self.delta_lock = threading.Lock()
        self.delta = DeltaStream()

    def changes(self, cursor):
        with self.delta_lock:
            return self.delta.respond(self.read(), cursor)

    def accept(self, message):
        validate(message)
        source = message["source_id"]
        with self.lock:
            old = self.sources.get(source)
            if old:
                previous = old["snapshot"]
                if previous["session_id"] == message["session_id"]:
                    if message["sequence"] <= previous["sequence"]:
                        return False
                elif message["captured_at_unix_ms"] <= previous["captured_at_unix_ms"]:
                    return False
            if source not in self.sources and len(self.sources) >= 32:
                raise ValueError("Source limit exceeded")
            self.sources[source] = {"snapshot": message, "received_at_unix_ms": int(time.time() * 1000)}
        return True

    def read(self):
        with self.read_lock:
            return self._read()

    def _read(self):
        for path in self.paths:
            try:
                if not path.exists():
                    continue
                if path.stat().st_size > LIMIT:
                    raise ValueError("Snapshot exceeds 2 MiB")
                self.accept(json.loads(path.read_text(encoding="utf-8")))
                self.errors.pop(str(path), None)
            except (OSError, ValueError, TypeError) as error:
                self.errors[str(path)] = str(error)
        now = int(time.time() * 1000)
        with self.lock:
            sources = []
            for record in self.sources.values():
                snapshot = record["snapshot"]
                age = max(0, now - min(record["received_at_unix_ms"], snapshot["captured_at_unix_ms"]))
                sources.append({**record, "age_ms": age, "stale": age > 3000})
        return {"schema_version": 1, "server_time_unix_ms": now, "sources": sources,
                "errors": list(self.errors.values())}


class Handler(BaseHTTPRequestHandler):
    def reply(self, status, body, content_type="application/json; charset=utf-8"):
        data = body if isinstance(body, bytes) else json.dumps(body, ensure_ascii=False).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Content-Security-Policy", "default-src 'self'; style-src 'self'; script-src 'self'; frame-ancestors 'none'")
        self.end_headers()
        self.wfile.write(data)

    def allowed(self):
        port = self.server.server_port
        hosts = (f"127.0.0.1:{port}", f"localhost:{port}")
        return self.headers.get("Host") in hosts and self.headers.get("Origin") in (None, *("http://" + h for h in hosts))

    def do_GET(self):
        if not self.allowed():
            return self.reply(403, {"error": "Local origin required"})
        route = self.path.split("?", 1)[0]
        if route == "/api/state":
            return self.reply(200, self.server.store.read())
        if route == "/api/changes":
            cursor = parse_qs(urlsplit(self.path).query).get("cursor", [""])[0]
            return self.reply(200, self.server.store.changes(cursor[:128]))
        assets = {"/": ("index.html", "text/html"), "/app.js": ("app.js", "text/javascript"),
                  "/npc-view.js": ("npc-view.js", "text/javascript"),
                  "/style.css": ("style.css", "text/css")}
        if route not in assets:
            return self.reply(404, {"error": "Not found"})
        filename, kind = assets[route]
        self.reply(200, (ROOT / filename).read_bytes(), kind + "; charset=utf-8")

    def do_POST(self):
        if not self.allowed():
            return self.reply(403, {"error": "Local origin required"})
        if self.path != "/api/snapshot":
            return self.reply(404, {"error": "Not found"})
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= LIMIT or self.headers.get_content_type() != "application/json":
                raise ValueError("Expected JSON body, maximum 2 MiB")
            self.connection.settimeout(3)
            body = self.rfile.read(length)
            accepted = self.server.store.accept(json.loads(body.decode("utf-8")))
            self.reply(200, {"accepted": accepted})
        except (ValueError, TypeError, OSError) as error:
            self.reply(400, {"error": str(error)})

    def log_message(self, *_):
        pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--snapshot", action="append", type=Path)
    parser.add_argument("--no-browser", action="store_true")
    args = parser.parse_args()
    repo = ROOT.parent
    paths = args.snapshot or [ROOT / "world-state.json", *[
        repo / f"BaseProject_SE/x64/{config}/Monitor/world-state.json" for config in ("Debug", "Release")]]
    server = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    server.daemon_threads = True
    server.store = Store(paths)
    url = f"http://127.0.0.1:{server.server_port}/"
    print(f"Local world monitor: {url}\nCtrl+C to stop.")
    if not args.no_browser:
        webbrowser.open(url, new=1)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
