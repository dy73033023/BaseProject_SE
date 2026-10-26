"use strict";

const NpcView = (() => {
    const roles = {
        guard: "경비병", scout: "정찰병", medic: "의무병",
        quartermaster: "보급관", engineer: "기술병", resident: "피난민"
    };

    function key(snapshot, worldId, entityId) {
        return JSON.stringify([snapshot.source_id, snapshot.session_id, worldId, entityId]);
    }

    function matches(entity, filter, tracked) {
        const search = `${entity.name} ${entity.entity_id} ${entity.workplace || ""} ${roles[entity.role] || entity.role || ""}`.toLocaleLowerCase();
        return (!filter.kind || entity.kind === filter.kind)
            && (!filter.role || entity.role === filter.role)
            && (!filter.state || entity.state === filter.state)
            && (!filter.trackedOnly || tracked)
            && search.includes(filter.search.toLocaleLowerCase());
    }

    function readTracking(raw) {
        try {
            const value = JSON.parse(raw);
            if (!Array.isArray(value)) return [];
            const unique = new Map();
            for (const entry of value.slice(0, 128)) {
                if (entry && typeof entry.key === "string" && entry.key.length < 2048
                    && typeof entry.name === "string" && entry.name.length <= 256) {
                    unique.set(entry.key, {key: entry.key, name: entry.name});
                }
            }
            return [...unique.values()];
        } catch {
            return [];
        }
    }

    function villageWorlds(sources) {
        return sources.flatMap(source => source.snapshot.worlds
            .filter(world => world.world_kind === "village" || world.world_id === "kadaku_village")
            .map(world => ({...world, source})));
    }

    function recentChanges(previous, rows, at) {
        const events = [];
        const next = new Map();
        for (const row of rows) {
            const old = previous.get(row.key);
            next.set(row.key, row);
            if (!old || row.stale) continue;
            if (old.state !== row.state) {
                events.push({name: row.name, state: row.state, town: row.townKey || row.homeTown || row.home_town_id, at});
            } else if (old.service_ready_in_seconds > 0 && row.service_ready_in_seconds === 0) {
                events.push({name: row.name, state: "service_ready", town: row.townKey || row.homeTown || row.home_town_id, at});
            }
        }
        return {next, events};
    }

    function applyDelta(state, message) {
        if (message.full) return message.state;
        const sources = new Map(state.sources.map(source => [source.snapshot.source_id, source]));
        let result = {...state};
        for (const patch of message.patches) {
            for (const id of patch.remove_sources) sources.delete(id);
            for (const update of patch.sources) {
                const old = update.reset ? null : sources.get(update.source_id);
                const worlds = new Map((old?.snapshot.worlds || []).map(world => [world.world_id, world]));
                for (const id of update.remove_worlds) worlds.delete(id);
                for (const change of update.worlds) {
                    const entities = new Map((worlds.get(change.world_id)?.entities || []).map(entity => [entity.entity_id, entity]));
                    for (const id of change.remove) entities.delete(id);
                    for (const entity of change.upsert) entities.set(entity.entity_id, entity);
                    worlds.set(change.world_id, {...change.meta, entities: [...entities.values()]});
                }
                sources.set(update.source_id, {...update.meta,
                    snapshot: {...update.meta.snapshot, worlds: [...worlds.values()]}});
            }
            result = {...result, server_time_unix_ms: patch.server_time_unix_ms, errors: patch.errors};
        }
        return {...result, sources: [...sources.values()]};
    }

    return {roles, key, matches, readTracking, villageWorlds, recentChanges, applyDelta};
})();

if (typeof module !== "undefined") module.exports = NpcView;
