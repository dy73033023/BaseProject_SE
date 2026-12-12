# 회색 보루 · NPC 모니터

현재 기준: 2026-10-21. 시작 마을 주민의 근황을 가장 먼저 보는 로컬 HTML 화면이다. Python 3.9 이상 표준 라이브러리와 Edge 또는 Chrome을 사용한다.

## 실행과 종료

Visual Studio에서 빌드 후 F5/Ctrl+F5로 실행하면 모니터 파일을 실행 폴더의 `Monitor`로 복사하고 숨겨진 Python 서버와 독립 브라우저 창을 연다. 게임이 있는 모니터 작업 영역을 게임 62%, 관측 창 38%로 나눈다. 실행 폴더별 20000~49999 로컬 포트를 쓰며 남아 있는 해당 관측 창은 재사용한다. 브라우저 프로필은 `%LOCALAPPDATA%/SimpleGame/MonitorBrowser`다.

게임 종료 시 자동 서버는 종료하고 브라우저는 마지막 상태를 표시한다. 자동 실행 실패는 실행 폴더의 `Monitor/launch-error.log` 또는 Visual Studio 디버그 출력에서 확인한다. Python 검색은 `py -3`, `python.exe` 순서다. 프로그램 파일을 열기만 해서는 실행하지 않는다.

수동 실행: `Monitor/StartMonitor.cmd`, 또는 `python Monitor/server.py --snapshot "실행폴더/Monitor/world-state.json" --port 8765`. `--snapshot`은 여러 개 지정 가능하고 `--no-browser`로 서버만 실행할 수 있다. 같은 출력 폴더의 게임 여러 개는 같은 파일을 쓰므로 출력 경로당 한 게임을 대상으로 한다. 서버는 127.0.0.1에만 바인딩한다.

## 첫 화면

- 마을 NPC 수·활동 인원·지원 가능 인원·관심 인원, 최근 관측된 행동 변화 5개.
- 이름/근무지 검색, 역할·행동 필터, 관심 NPC만 보기. 관심 NPC를 목록 위에 정렬한다.
- 이름·역할·근무지·행동·치료/상점 지원 상태가 기본 정보다. 체력과 좌표는 개별 펼치기로 본다.
- 전장 공세·적 수·소지품·의뢰·다른 월드는 하단 펼치기다. FPS·Draw Call·내부 ID를 기본 카드에 반복 표시하지 않는다.
- 관심 목록은 최대 128명, 브라우저 저장소에 유지한다. 프로젝트·세션·월드·Actor ID로 구분해 재시작한 다른 NPC로 바꾸지 않는다. 현재 목록에 없는 관심 대상은 별도 해제 영역에 둔다.

근황은 매 수신 값의 실제 상태 차이를 비교한 관측 기록이다. 첫 수신 인원이나 오래된 수신값으로 새 사건을 만들지 않는다. 0.5초 간격으로 갱신하고 3초 이상 오래되거나 연결이 끊기면 마지막 값임을 표시한다. NPC는 현재 비전투 지원 인원으로 피해/사망 시스템이 없다. 웹에서는 조회·검색·관심 등록만 하며 NPC 제어 명령은 보내지 않는다.

## 게임과 JSON 계약

2026-12-12 선택형 거점 방어: 월드의 `exploration.relay_defense`에 `active`, `slot`(0~2, 비활성 -1), `held_seconds`, `remaining_seconds`, `kill_count`, `completed_count`를 추가한다. 진행 중 작전은 일시 상태이고 완료 수만 거점 기록에 보존한다. 기존 NPC 우선 화면과 읽기 전용 관측 범위는 유지하며, 이 부가 객체를 별도 웹 제어 명령으로 사용하지 않는다. 비활성일 때 remaining_seconds는 0이다.

C++ 메인 스레드에서 읽은 스냅샷을 별도 쓰기 스레드가 실행 파일 옆 `Monitor/world-state.json`에 임시 파일 후 원자 교체한다. 단일 최신 스냅샷만 유지한다. 웹 조회는 `GET /api/state`, 다른 프로젝트의 JSON 수신은 `POST /api/snapshot`이다. `Content-Type: application/json`으로 전체 스냅샷을 보내며 부분 변경 메시지가 아니다. 허용 Host/Origin은 동일한 로컬 주소로 제한한다.

필수 최상위 필드: `schema_version:1`, `type:"world_snapshot"`, `source_id`, `session_id`, 증가하는 `sequence`, `captured_at_unix_ms`, `worlds`.

월드 필수 필드: `world_id`, `name`, `loaded`, `active`, `state`, `towns[{town_id,name}]`, `entities`. 엔티티 필수 필드: `entity_id`, `town_id`, `kind`(npc/monster/player), `name`, `state`, `health`, `max_health`, `position{x,y}`. ID는 프로젝트/세션/월드 범위로 해석한다. 동일 세션의 중복/역순 sequence와 이전 세션의 오래된 데이터는 무시한다.

새 선택 필드:

- 월드 `world_kind`: village/battlefield. 시작 마을은 `kadaku_village`, 전장은 `kadaku_battlefield`.
- `residents_simulating`: 마을 배경 갱신 여부. 마을은 플레이어가 전장에 있어도 주민을 갱신한다. 최상위 `simulation_running:false`이면 게임 창 비활성으로 전체 갱신이 정지한 상태다.
- `wave`: 공세 번호, 마을은 0. `activities{credits,salvage,finished,contracts}`는 의뢰/소지품이다.
- NPC `role`, `workplace`, `home_town_id`, `ai_tier`, `threatened`, `service_ready_in_seconds`.

월드 최대 32개, 구역 최대 128개/월드, 총 엔티티 최대 10000개/프로젝트, 본문 최대 2MiB, 프로젝트 최대 32개. 유한한 숫자·체력 범위·구역 참조·중복 ID·선택 필드를 검증한다. 미로딩 월드는 인원 0을 확정하지 않는다. 실제 NPC는 마을 32명이며 전장에는 배치하지 않는다. 마을 밖으로 전장 적을 공유하지 않는다.

계측: `monitor.world_snapshot`, `monitor.publish`, `monitor.snapshot_bytes`, `village.background_update`, `npc.*`. 최종 학기 프로젝트의 통합 방식은 미정이며 이 로컬 연결이 최종 네트워크 구조를 고정하지 않는다.

## 검증

`node Monitor/test_npc_view.js`는 관심 식별자·검색·마을 우선 선택·근황 관측을 검사한다. `python -m unittest discover -s Monitor -p test_server.py -v`는 데이터와 파일/HTTP 경로 전체를 검사한다. 이번에는 네트워크·임시 파일 I/O를 제외한 순수 데이터 6개와 JavaScript 검사를 수행했다. 실제 게임·브라우저 실행 및 60FPS 성능 검증은 사용자 확인 대상이다.


## 다섯 마을 확장과 전송 최적화 — 2026-10-21

현재 NPC는 마을당 20명, 다섯 마을 총 100명이다. 각 마을은 상단 카드와 마을 필터로 선택한다. `town.atmosphere{theme,mood,population,active,support_ready,nearby_monsters}`로 실제 테마/분위기 지표를 받는다. 자세한 계산 기준과 원거리 AI 해석은 [다섯 마을 확장](../다섯_마을_확장.md)을 따른다. 기존 32명·시작 마을 하나라는 설명은 이전 구현 이력이다.

웹 기본 조회는 `/api/changes?cursor=...`이다. 처음에는 `full:true,state,cursor`, 이후 `full:false,patches,cursor`를 받는다. patch의 source별 `meta`와 world별 `meta/upsert/remove`를 적용하고 `reset:true`이면 해당 세션의 이전 월드를 비운다. 생성·소멸·상태 변화와 좌표가 변한 개체만 upsert/remove하며 정지 개체는 반복 전송하지 않는다. 마지막 32개 변경 묶음 이후의 커서, 알 수 없는 서버 커서는 전체 상태를 다시 보낸다. 좌표는 1 단위로 반올림한다. 기존 전체 조회 `/api/state`와 수신 `/api/snapshot`은 유지한다.

`python -m unittest discover -s Monitor -p test_delta.py -v`는 정지 좌표 억제·스폰/삭제·세션/커서 복구·Store 연결을 검사한다. 파일/HTTP를 제외한 순수 데이터 검사와 JavaScript 병합 검사를 수행하며 게임 빌드·실행은 하지 않는다.

이번 확장의 최종 확인: Python 순수 데이터 검사 11개와 JavaScript 변경분 병합/식별/필터 검사가 통과했다. 프로젝트 참조·Python 구문·포맷·에셋 해시·diff 검사를 수행했다. 게임 및 C++ 검사는 빌드/실행하지 않았다.
