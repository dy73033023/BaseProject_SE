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
                events.push({name: row.name, state: row.state, at});
            } else if (old.service_ready_in_seconds > 0 && row.service_ready_in_seconds === 0) {
                events.push({name: row.name, state: "service_ready", at});
            }
        }
        return {next, events};
    }

    return {roles, key, matches, readTracking, villageWorlds, recentChanges};
})();

if (typeof module !== "undefined") module.exports = NpcView;
