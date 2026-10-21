"use strict";
const assert = require("node:assert/strict");
const view = require("./npc-view.js");

const snapshot = {source_id: "game", session_id: "first"};
const key = view.key(snapshot, "world", "42");
assert.notEqual(key, view.key({...snapshot, session_id: "second"}, "world", "42"));
assert.notEqual(key, view.key(snapshot, "other-world", "42"));
assert.notEqual(key, view.key({...snapshot, source_id: "other-game"}, "world", "42"));
const entity = {kind: "npc", role: "medic", state: "working", name: "미라", entity_id: "42"};
const filter = {kind: "npc", role: "medic", state: "working", trackedOnly: true, search: "의무병"};
assert.equal(view.matches(entity, filter, true), true);
assert.equal(view.matches(entity, filter, false), false);
assert.equal(view.matches({...entity, role: "guard"}, filter, true), false);
assert.equal(view.matches({...entity, state: "dormant"}, filter, true), false);
assert.deepEqual(view.readTracking("invalid JSON"), []);
assert.deepEqual(view.readTracking('{"key":"bad"}'), []);
assert.deepEqual(view.readTracking(JSON.stringify([{key, name: "미라"}, {key, name: "미라"}, {key: 42}])),
    [{key, name: "미라"}]);
assert.equal(view.readTracking(JSON.stringify(Array.from({length: 200}, (_, i) => ({key: String(i), name: "NPC"})))).length, 128);
console.log("NPC monitoring checks passed: identity isolation, filters, saved tracking validation and limits.");

const village = {world_id: "kadaku_village", world_kind: "village", entities: []};
const battlefield = {world_id: "kadaku_battlefield", world_kind: "battlefield", entities: []};
const sources = [{snapshot: {...snapshot, worlds: [battlefield, village]}}];
assert.equal(view.villageWorlds(sources).length, 1);
assert.equal(view.villageWorlds(sources)[0].world_id, "kadaku_village");
const initial = {key: "npc", name: "미라", state: "working", service_ready_in_seconds: 0, stale: false};
assert.equal(view.recentChanges(new Map(), [initial], 100).events.length, 0);
const old = new Map([[initial.key, initial]]);
assert.equal(view.recentChanges(old, [{...initial, state: "talking"}], 200).events[0].state, "talking");
assert.equal(view.recentChanges(old, [{...initial, state: "talking", stale: true}], 200).events.length, 0);
assert.equal(view.matches({...entity, workplace: "의무소"}, {...filter, search: "의무소"}, true), true);
console.log("Village priority, workplace search and observed activity checks passed.");
