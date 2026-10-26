"use strict";
const $ = id => document.getElementById(id);
const instance = new URLSearchParams(location.search).get("instance");
if (instance && /^[a-f0-9]{10}$/.test(instance)) document.title = `월드 관측실 · ${instance}`;
const labels = {
    idle: "대기", moving: "이동", patrolling: "순찰", working: "근무", resting: "지원 준비",
    talking: "대화", alert: "경계", sheltering: "대피", dormant: "원거리 대기", waiting: "이동 대기",
    service_ready: "지원 준비 완료", playing: "활동 중", paused: "일시정지", stats: "능력치 확인",
    journal: "수첩 확인", shop: "보급 교환", map: "지역 지도 확인", craft: "제작·정비", dead: "후송 대기", suspended: "대기 중", unloaded: "미방문",
    available: "미수락", active: "진행 중", ready: "보고 가능", claimed: "완료"
};
let state = {sources: [], errors: []};
let tracked = [];
let previous = new Map();
let recent = [];
let cursor = "";
let villageOptionSignature = "";
const expanded = new Set();
try {
    tracked = NpcView.readTracking(localStorage.getItem("world-monitor.tracked-npcs.v1"));
} catch {
    $("trackingNotice").textContent = "관심 목록은 현재 창에서만 유지됩니다.";
}

function node(tag, text, className) {
    const element = document.createElement(tag);
    if (text !== undefined) element.textContent = text;
    if (className) element.className = className;
    return element;
}

function watch(key, name) {
    const exists = tracked.some(entry => entry.key === key);
    if (exists) tracked = tracked.filter(entry => entry.key !== key);
    else if (tracked.length < 128) tracked.push({key, name});
    else {
        $("trackingNotice").textContent = "관심 등록 한도는 128명입니다. 이전 항목을 해제해 주세요.";
        return;
    }
    try {
        localStorage.setItem("world-monitor.tracked-npcs.v1", JSON.stringify(tracked));
    } catch {
        $("trackingNotice").textContent = "관심 목록을 저장하지 못했습니다. 현재 창에서는 유지됩니다.";
    }
    render();
}

function service(row) {
    if (row.role === "quartermaster") return "상점 이용 가능";
    if (row.role !== "medic") return "";
    if (typeof row.service_ready_in_seconds !== "number") return "지원 정보 없음";
    if (row.threatened) return "안전 확보 필요";
    return row.service_ready_in_seconds > 0 ? `치료 ${Math.ceil(row.service_ready_in_seconds)}초 후` : "치료 가능";
}

function villageRows() {
    return NpcView.villageWorlds(state.sources).flatMap(world => world.entities
        .filter(entity => entity.kind === "npc")
        .map(entity => ({...entity, world, stale: world.source.stale,
            townKey: JSON.stringify([world.source.snapshot.source_id, world.world_id, entity.home_town_id]),
            key: NpcView.key(world.source.snapshot, world.world_id, entity.entity_id)})));
}

function updateRecent(rows) {
    const change = NpcView.recentChanges(previous, rows, Date.now());
    previous = change.next;
    recent = [...change.events.reverse(), ...recent].slice(0, 100);
}

function render() {
    const focusKey = document.activeElement?.dataset?.focusKey;
    const allRows = villageRows();
    const villages = NpcView.villageWorlds(state.sources);
    const townStats = villages.flatMap(world => world.towns.filter(town => town.atmosphere).map(town => ({...town, stale: world.source.stale,
        key: JSON.stringify([world.source.snapshot.source_id, world.world_id, town.town_id])})));
    const selected = $("village").value;
    const options = townStats.map(town => new Option(town.name, town.key));
    const signature = townStats.map(town => town.key + town.name).join("|");
    if (options.length && signature !== villageOptionSignature) {
        $("village").replaceChildren(...options);
        $("village").value = townStats.some(town => town.key === selected) ? selected : townStats[0].key;
        villageOptionSignature = signature;
    }
    const rows = allRows.filter(row => row.townKey === $("village").value);
    const moods = {calm: "평온", busy: "활기", tense: "경계"};
    $("villages").replaceChildren(...townStats.map(town => {
        const data = town.atmosphere;
        const card = node("button", undefined, "village-stat" + (town.key === $("village").value ? " selected" : ""));
        card.dataset.focusKey = "village:" + town.key;
        card.append(node("strong", town.name), node("span", `${data.theme} · ${moods[data.mood] || data.mood}`),
            node("span", `NPC ${data.population} · 활동 ${data.active} · 지원 ${data.support_ready}`),
            node("span", town.stale ? "마지막 수신 상태" : `주변 적 ${data.nearby_monsters}마리`, town.stale ? "warning" : "muted"));
        card.setAttribute("aria-pressed", String(town.key === $("village").value));
        card.addEventListener("click", () => { $("village").value = town.key; render(); });
        return card;
    }));
    const watched = new Set(tracked.map(entry => entry.key));
    const alive = rows.filter(row => row.health > 0 && row.state !== "dead");
    const working = alive.filter(row => ["working", "patrolling", "talking", "alert"].includes(row.state));
    const supporting = alive.filter(row => row.role === "quartermaster" ||
        (row.role === "medic" && row.service_ready_in_seconds === 0 && !row.threatened));
    const summaries = [["마을 NPC", alive.length], ["활동 중", working.length], ["지원 가능", supporting.length],
        ["관심 NPC", rows.filter(row => watched.has(row.key)).length]];
    $("totals").replaceChildren(...summaries.map(([label, count]) => {
        const card = node("div", undefined, "total");
        card.append(node("span", label), node("strong", villages.length ? count : "—"));
        return card;
    }));
    const stale = villages.some(world => world.source.stale);
    const stopped = villages.some(world => world.source.snapshot.simulation_running === false);
    $("notice").textContent = state.errors.length ? `수신 오류 · ${state.errors.join(" / ")}`
        : !villages.length ? "시작 마을 데이터를 기다리고 있습니다. 게임을 빌드한 뒤 실행해 주세요."
        : stale ? "갱신 중단 · 아래 내용은 마지막 수신 상태입니다."
        : stopped ? "게임 창 비활성 · 주민 시뮬레이션 일시정지"
        : "주민 상태 수신 중 · 전장 출격 중에도 마을의 일과를 관측합니다.";
    $("notice").classList.toggle("warning", stale || !!state.errors.length);
    $("recent").replaceChildren(...recent.filter(event => !event.town || event.town === $("village").value).slice(0, 5).map(event => {
        const item = node("li");
        item.append(node("time", new Date(event.at).toLocaleTimeString("ko-KR", {hour12: false})),
            node("span", `${event.name} · ${labels[event.state] || event.state}`));
        return item;
    }));
    if (!$("recent").children.length) $("recent").append(node("li", rows.length ? "관측을 시작했습니다. 행동이 바뀌면 여기에 표시됩니다." : "수신 대기 중", "muted"));
    const filter = {kind: "npc", role: $("role").value, state: $("behavior").value,
        trackedOnly: $("trackedOnly").checked, search: $("search").value};
    const filtered = rows.filter(row => NpcView.matches(row, filter, watched.has(row.key)));
    filtered.sort((a, b) => Number(watched.has(b.key)) - Number(watched.has(a.key))
        || Number(b.threatened) - Number(a.threatened)
        || (a.workplace || "").localeCompare(b.workplace || "", "ko") || a.name.localeCompare(b.name, "ko"));
    $("rowInfo").textContent = `${filtered.length}명 표시 · 전체 주민 ${allRows.length}명 · 관심 NPC 먼저`;
    $("residents").replaceChildren(...filtered.map(row => {
        const card = node("article", undefined, "resident" + (watched.has(row.key) ? " watched" : "") + (row.stale ? " stale" : ""));
        const heading = node("div", undefined, "resident-head");
        const button = node("button", watched.has(row.key) ? "관심 해제" : "관심 등록");
        button.setAttribute("aria-pressed", String(watched.has(row.key)));
        button.setAttribute("aria-label", `${row.name} ${watched.has(row.key) ? "관심 해제" : "관심 등록"}`);
        button.dataset.focusKey = row.key;
        button.addEventListener("click", () => watch(row.key, row.name));
        heading.append(node("h3", row.name), button);
        const status = node("div", undefined, "status");
        status.append(node("span", row.stale ? "마지막 수신값" : labels[row.state] || row.state, row.threatened ? "warning" : "badge"),
            node("span", service(row)));
        card.append(heading, node("div", `${NpcView.roles[row.role] || "NPC"} · ${row.workplace || row.world.name}`, "workplace"), status);
        const detail = node("details");
        detail.open = expanded.has(row.key);
        detail.append(node("summary", "위치 · 체력"), node("p", `체력 ${row.health.toFixed(0)} / ${row.max_health.toFixed(0)} · 위치 ${row.position.x.toFixed(0)}, ${row.position.y.toFixed(0)}`));
        detail.addEventListener("toggle", () => detail.open ? expanded.add(row.key) : expanded.delete(row.key));
        card.append(detail);
        return card;
    }));
    if (!filtered.length) $("residents").append(node("div", "표시할 NPC가 없습니다. 필터 또는 게임 연결을 확인해 주세요.", "empty"));
    const keys = new Set(allRows.map(row => row.key));
    const missing = tracked.filter(entry => !keys.has(entry.key));
    $("missingTracking").hidden = missing.length === 0;
    $("missing").replaceChildren(...missing.map(entry => {
        const item = node("p", `${entry.name} · 현재 마을 목록에 없음 `);
        const remove = node("button", "해제");
        remove.addEventListener("click", () => watch(entry.key, entry.name));
        item.append(remove);
        return item;
    }));
    renderWorlds();
    if (focusKey) {
        const focused = [...document.querySelectorAll("button[data-focus-key]")].find(button => button.dataset.focusKey === focusKey);
        focused?.focus({preventScroll: true});
    }
}

function renderWorlds() {
    $("worlds").replaceChildren(...state.sources.flatMap(source => source.snapshot.worlds.map(world => {
        const card = node("article", undefined, "card");
        const monsters = world.entities.filter(entity => entity.kind === "monster" && entity.health > 0).length;
        card.append(node("h3", world.name), node("div", !world.loaded ? "미방문 · 전장 데이터 대기"
            : `${labels[world.state] || world.state}${world.active ? " · 플레이 중" : ""}`));
        if (world.loaded && world.world_kind === "battlefield") card.append(node("div", `공세 ${world.wave || 1} · 티라니드 ${monsters}마리`));
        else if (world.loaded && world.world_kind === "village") card.append(node("div", `마을 사이 사냥터 · 몬스터 ${monsters}마리`));
        if (world.activities) {
            card.append(node("div", `보급 증서 ${world.activities.credits} · 회수 물자 ${world.activities.salvage}`));
            for (const contract of world.activities.contracts) {
                card.append(node("div", `${contract.name} · ${labels[contract.state]} · ${contract.progress}/${contract.required}`));
            }
        }
        if (source.stale) card.append(node("div", "갱신 중단 · 마지막 수신값", "warning"));
        return card;
    })));
}

for (const [value, label] of Object.entries(NpcView.roles)) $("role").append(new Option(label, value));
for (const value of ["working", "patrolling", "talking", "resting", "idle", "alert", "sheltering", "waiting"]) {
    $("behavior").append(new Option(labels[value], value));
}
for (const id of ["village", "role", "behavior", "search", "trackedOnly"]) $(id).addEventListener("input", render);
$("detach").addEventListener("click", () => {
    const windowRef = window.open(location.href, "WorldMonitorWindow", "popup=yes,width=850,height=1000,resizable=yes,scrollbars=yes");
    if (windowRef) windowRef.focus();
    else $("trackingNotice").textContent = "이 주소의 팝업을 허용한 뒤 다시 눌러 주세요.";
});
async function poll() {
    try {
        const response = await fetch("/api/changes?cursor=" + encodeURIComponent(cursor), {cache: "no-store", signal: AbortSignal.timeout(3000)});
        if (!response.ok) throw new Error("HTTP " + response.status);
        const message = await response.json();
        state = NpcView.applyDelta(state, message);
        cursor = message.cursor;
        $("connection").textContent = `수신 ${new Date().toLocaleTimeString("ko-KR", {hour12: false})}`;
        updateRecent(villageRows());
        render();
    } catch {
        cursor = "";
        $("connection").textContent = "연결 끊김 · 재연결 중";
        for (const source of state.sources) source.stale = true;
        render();
        $("notice").textContent = "서버 연결 중단 · 마지막 수신 상태를 표시합니다.";
    } finally {
        setTimeout(poll, 500);
    }
}
poll();
