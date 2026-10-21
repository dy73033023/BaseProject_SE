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
        const search = `${entity.name} ${entity.entity_id} ${roles[entity.role] || entity.role || ""}`.toLocaleLowerCase();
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

    return {roles, key, matches, readTracking};
})();

if (typeof module !== "undefined") module.exports = NpcView;
