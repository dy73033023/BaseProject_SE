"use strict";
const instance = new URLSearchParams(location.search).get("instance");
if (instance && /^[a-f0-9]{10}$/.test(instance)) {
    document.title = `월드 관측실 · ${instance}`;
}
const $ = id => document.getElementById(id);
const labels = {playing:"진행 중", paused:"일시정지", suspended:"비활성 월드", unloaded:"미로딩", intro:"시작 안내", stats:"능력치 확인", dead:"사망", idle:"대기", moving:"이동", tracking:"추적", attacking:"공격", staggered:"경직", npc:"NPC", monster:"몬스터", player:"플레이어"};
Object.assign(labels, {
    journal: "의뢰 수첩", shop: "보급 상점", available: "미수락", active: "진행 중", ready: "보고 가능", claimed: "완료",
    patrolling: "순찰", working: "근무", resting: "지원 준비", talking: "대화",
    alert: "경계", sheltering: "대피", dormant: "원거리 대기", waiting: "이동 대기"
});
let state = {sources:[], errors:[]};
let page = 0;
let tracked = [];
try {
    tracked = NpcView.readTracking(localStorage.getItem("world-monitor.tracked-npcs.v1"));
} catch {
    $("trackingNotice").textContent = "브라우저 저장소를 사용할 수 없어 관심 목록은 이 창에서만 유지됩니다.";
}

function entityKey(entity) {
    return NpcView.key(entity.town.world.source.snapshot, entity.town.world.world_id, entity.entity_id);
}

function toggleTracked(key, name) {
    if (tracked.some(entry => entry.key === key)) {
        tracked = tracked.filter(entry => entry.key !== key);
    } else if (tracked.length < 128) {
        tracked.push({key, name});
    } else {
        $("trackingNotice").textContent = "관심 NPC는 최대 128명입니다. 이전 항목을 해제해 주세요.";
        return;
    }
    try {
        localStorage.setItem("world-monitor.tracked-npcs.v1", JSON.stringify(tracked));
    } catch {
        $("trackingNotice").textContent = "관심 목록을 브라우저에 저장하지 못했습니다. 현재 창에서는 유지됩니다.";
    }
    render();
}

function npcDetails(entity) {
    const home = entity.town.world.towns.find(town => town.town_id === entity.home_town_id);
    const tier = entity.ai_tier === "distant" ? "원거리 AI 대기" : entity.ai_tier === "active" ? "주변 AI 활성" : "AI 정보 없음";
    const readiness = typeof entity.service_ready_in_seconds !== "number" ? "정보 없음"
        : entity.service_ready_in_seconds > 0 ? Math.ceil(entity.service_ready_in_seconds) + "초 후"
        : entity.threatened ? "위험 해소 후 가능" : "가능";
    const service = ["medic", "quartermaster"].includes(entity.role) ? ` · 지원 ${readiness}` : "";
    return `소속: ${home?.name || "미제공"} · ${tier}${service}`;
}

function renderTracked(all) {
    const entities = new Map();
    for (const world of all) {
        for (const entity of world.entities.filter(e => e.kind === "npc")) {
            const town = {...world.towns.find(t => t.town_id === entity.town_id), world};
            const row = {...entity, town};
            entities.set(entityKey(row), row);
        }
    }
    $("tracked").replaceChildren(...tracked.map(entry => {
        const entity = entities.get(entry.key);
        const card = node("article", undefined, "card" + (!entity || entity.town.world.source.stale ? " stale" : ""));
        card.append(node("h3", entity?.name || entry.name));
        if (entity) {
            card.append(node("div", `${NpcView.roles[entity.role] || "NPC"} · ${labels[entity.state] || entity.state}`, "meta"),
                node("div", `${entity.town.world.name} / ${entity.town.name}`, "meta"),
                node("div", `체력 ${entity.health.toFixed(0)} / ${entity.max_health.toFixed(0)} · 위치 ${entity.position.x.toFixed(0)}, ${entity.position.y.toFixed(0)}`, "meta"),
                node("div", npcDetails(entity), "meta"),
                node("div", entity.town.world.source.stale ? "갱신 중단 · 마지막 수신 상태" : !entity.town.world.active ? "비활성 월드 · 시뮬레이션 정지" : entity.town.world.source.snapshot.simulation_running === false ? "게임 창 비활성 · 시뮬레이션 정지" : "수신 정상", "warning"));
        } else {
            card.append(node("div", "현재 수신 목록에 없음 · 삭제/새 탐사/게임 재시작 여부를 확인하세요.", "warning"));
        }
        const remove = node("button", "관심 해제");
        remove.addEventListener("click", () => toggleTracked(entry.key, entry.name));
        card.append(remove);
        return card;
    }));
    if (!tracked.length) $("tracked").append(node("div", "아래 NPC 목록에서 관심 등록을 선택하세요.", "empty"));
}
function node(tag, text, className) {
    const result = document.createElement(tag);
    if (text !== undefined) result.textContent = text;
    if (className) result.className = className;
    return result;
}
function options(select, values, title) {
    const selected = select.value;
    select.replaceChildren(new Option(title, ""), ...values.map(([id,name]) => new Option(name,id)));
    if (values.some(([id]) => id === selected)) select.value = selected;
}
function worlds() {
    return state.sources.flatMap(source => source.snapshot.worlds.map(world => ({...world, source,
        key:JSON.stringify([source.snapshot.source_id,world.world_id])})));
}
function render() {
    const all = worlds();
    renderTracked(all);
    options($("role"), Object.entries(NpcView.roles), "전체 역할");
    const behaviors = [...new Set(all.flatMap(w => w.entities.map(e => e.state)))].sort();
    if ($("behavior").value && !behaviors.includes($("behavior").value)) behaviors.push($("behavior").value);
    options($("behavior"), behaviors.map(value => [value, labels[value] || value]), "전체 상태");
    options($("world"), all.map(w => [w.key, `${w.name} · ${w.source.snapshot.source_id}`]), "전체 월드");
    const visible = all.filter(w => !$("world").value || w.key === $("world").value);
    $("activities").replaceChildren(...visible.filter(w => w.activities).map(world => {
        const data = world.activities;
        const card = node("article", undefined, "card" + (world.source.stale ? " stale" : ""));
        card.append(node("h3", world.name), node("div", `보급 증서 ${data.credits} · 회수 물자 ${data.salvage}`, "meta"));
        for (const contract of data.contracts) {
            card.append(node("div", `${contract.name} · ${labels[contract.state]} · ${contract.progress}/${contract.required}`, "meta"));
        }
        card.append(node("div", world.source.stale ? "갱신 중단 · 마지막 수신값" : data.finished ? "변경 작전 완료 · 자유 탐험 가능" : "지역 지원 작전 진행 중", "warning"));
        return card;
    }));
    if (!$("activities").children.length) $("activities").append(node("div", "활동 데이터를 기다리고 있습니다.", "empty"));
    const towns = visible.flatMap(w => w.towns.map(t => ({...t, world:w, key:JSON.stringify([w.key,t.town_id])})));
    options($("town"), towns.map(t => [t.key, `${t.name} · ${t.world.name}`]), "전체 구역");
    const filteredTowns = towns.filter(t => !$("town").value || t.key === $("town").value);
    const rows = filteredTowns.flatMap(t => t.world.entities.filter(e => e.town_id === t.town_id).map(e => ({...e,town:t})));
    const alive = rows.filter(e => e.health > 0 && e.state !== "dead");
    const summary = [["선택한 월드",visible.length],["마을·구역",filteredTowns.length],["살아 있는 NPC",alive.filter(e=>e.kind==="npc").length],["살아 있는 몬스터",alive.filter(e=>e.kind==="monster").length]];
    $("totals").replaceChildren(...summary.map(([name,count]) => {
        const card = node("article",undefined,"card");
        const unknown = name.startsWith("살아") && visible.some(w=>!w.loaded);
        card.append(node("h3",name),node("div",state.sources.length ? `${count}${unknown ? " + 미확인" : ""}` : "—","number"));
        return card;
    }));
    const regionCards = filteredTowns.map(t => {
        const entities = t.world.entities.filter(e => e.town_id === t.town_id && e.health > 0 && e.state !== "dead");
        const npc = entities.filter(e=>e.kind==="npc").length, monsters = entities.filter(e=>e.kind==="monster").length;
        const card = node("article",undefined,"card" + (t.world.source.stale ? " stale" : ""));
        card.append(node("h3",t.name),node("div",t.world.name,"meta"),
            node("div",`${labels[t.world.state] || t.world.state} · ${monsters ? "적대 개체 존재" : "적대 개체 없음"}`,"meta"),
            node("div",`NPC ${npc}명 · 몬스터 ${monsters}마리`,"meta"),
            node("div", `NPC 경계/대피 ${entities.filter(e => e.kind === "npc" && e.threatened).length}명 · 원거리 대기 ${entities.filter(e => e.kind === "npc" && e.ai_tier === "distant").length}명`, "meta"),
            node("div",t.world.source.snapshot.simulation_running === false ? "게임 창 비활성 · 시뮬레이션 정지" : `Draw Call: ${t.world.source.snapshot.draw_call_count ?? "미제공"}`,"meta"),
            node("div",t.world.source.stale ? "갱신 중단 · 마지막 수신값" : "수신 정상",t.world.source.stale ? "warning" : "meta"));
        return card;
    });
    for (const world of visible.filter(w=>!w.loaded)) {
        const card=node("article",undefined,"card");
        card.append(node("h3",world.name),node("div","미로딩 · 개체 수 미확인","meta"));
        regionCards.push(card);
    }
    $("regions").replaceChildren(...regionCards);
    if (!regionCards.length) $("regions").append(node("div","수신한 구역 정보가 없습니다.","empty"));
    const search = $("search").value.toLocaleLowerCase();
    const filtered = rows.filter(entity => NpcView.matches(entity, {
        kind: $("kind").value, role: $("role").value, state: $("behavior").value,
        trackedOnly: $("trackedOnly").checked, search
    }, tracked.some(entry => entry.key === entityKey(entity))));
    page = Math.min(page, Math.max(0, Math.ceil(filtered.length / 100) - 1));
    $("page").textContent = `${page + 1} / ${Math.max(1,Math.ceil(filtered.length / 100))}`;
    $("previous").disabled = page === 0;
    $("next").disabled = (page + 1) * 100 >= filtered.length;
    $("rowInfo").textContent = `검색 결과 ${filtered.length}개 · 페이지당 100개 · 마을 집계는 종류/이름 검색과 무관합니다.`;
    $("entities").replaceChildren(...filtered.slice(page * 100,(page + 1) * 100).map(e=> {
        const tr=node("tr"), name=node("td",e.name), region=node("td",e.town.world.name);
        name.append(node("small",e.entity_id)); region.append(node("small",e.town.name));
        const health=node("td",`${e.health.toFixed(0)} / ${e.max_health.toFixed(0)}`), bar=node("progress");
        bar.max=e.max_health;bar.value=e.health;bar.setAttribute("aria-label",`${e.name} 체력`);health.append(bar);
        const status = node("td", `${labels[e.state] || e.state}${e.town.world.source.stale ? " · 오래된 값" : ""}`);
        if (e.kind === "npc") status.append(node("small", npcDetails(e)));
        const tracking = node("td");
        if (e.kind === "npc") {
            const key = entityKey(e);
            const button = node("button", tracked.some(entry => entry.key === key) ? "관심 해제" : "관심 등록");
            button.addEventListener("click", () => toggleTracked(key, e.name));
            tracking.append(button);
        }
        tr.append(name, region, node("td", `${labels[e.kind]}${e.role ? " / " + (NpcView.roles[e.role] || e.role) : ""}`), status, health,
            node("td", `${e.position.x.toFixed(1)} / ${e.position.y.toFixed(1)}`), tracking);
        return tr;
    }));
    const stale = state.sources.filter(s=>s.stale).length;
    $("notice").textContent = state.errors.length ? `수신 오류: ${state.errors.join(" / ")}` : !state.sources.length ? "게임을 실행하거나 JSON 메시지를 보내면 상태가 표시됩니다. 현재 데이터가 없습니다." : stale ? `${stale}개 프로젝트의 갱신이 중단되었습니다. 표의 값은 마지막 수신 상태입니다.` : "상태 메시지를 수신하고 있습니다. 현재 게임의 마을 미분할 지역은 ‘미분할 구역’으로 표시됩니다.";
}
for (const id of ["world","town","kind","search","role","behavior","trackedOnly"]) $(id).addEventListener("input",()=>{page=0;render();});
$("previous").addEventListener("click",()=>{page--;render();});
$("next").addEventListener("click",()=>{page++;render();});
$("detach").addEventListener("click",()=>{
    const monitor = window.open(location.href,"WorldMonitorWindow","popup=yes,width=1360,height=900,resizable=yes,scrollbars=yes");
    if (monitor) monitor.focus();
    else $("notice").textContent = "브라우저에서 이 로컬 주소의 팝업을 허용한 뒤 다시 눌러 주세요.";
});
async function poll() {
    try {
        const response = await fetch("/api/state", {cache:"no-store", signal:AbortSignal.timeout(3000)});
        if (!response.ok) throw new Error("HTTP " + response.status);
        state = await response.json();
        $("connection").textContent = `로컬 연결 · ${new Date().toLocaleTimeString("ko-KR")}`;
        render();
    } catch (error) {
        $("connection").textContent = "서버 연결 끊김";
        for (const source of state.sources) source.stale = true;
        render();
        $("notice").textContent = "로컬 서버에 연결할 수 없습니다. 표시값은 마지막 수신 상태입니다. 자동 재연결 중입니다.";
    } finally { setTimeout(poll,500); }
}
poll();
