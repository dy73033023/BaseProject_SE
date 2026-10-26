# Resource 메시 적용 — 2026-10-21

사용자 요청에 따라 현재 플레이의 스프라이트·내장 도형 모델을 `BaseProject_SE/Resource/LowPoly_Blender_Kit`의 실제 GLB에서 변환한 메시로 교체했다. 원본 Blend/GLB/텍스처와 과거 PNG는 보존한다. 과거 PNG는 현재 플레이의 기본 표현이나 로딩 실패 대체물이 아니다.

## 배치

| 대상 | 적용 자산과 배치 |
|---|---|
| 플레이어 | `Titus_Deathwatch`, 현재 조준 방향에 따라 회전. 대기·달리기·근접 동작 연결 |
| 경비·정찰 | `NPC_Guard`, `NPC_Scout`. 지휘소와 출격장 주변 근무 |
| 의료·보급·기술·주민 | `NPC_Medic`, `NPC_Quartermaster`, `NPC_Technician`, `NPC_Refugee`. 해당 시설 주변에서 기존 행동·상호작용 유지 |
| 일반/정예 몬스터 | `Quad_Scavenger`, `Quad_Stalker`, `Quad_Siege`. 기존 AI·처치 보상 유지, 대기·달리기·공격 동작 연결 |
| 건물 | 기초·바닥·벽·창문·문·기둥·지붕·계단을 조립한 지휘소/안내소/의무소/창고/정비소/주거동 |
| 시설별 생활 소품 | 의무소 침대·의료 상자, 창고 선반·상자·드럼통, 정비소 발전기·작업대·렌치·망치, 거주 구역 침상·의자·조리 도구, 지휘소 탁자·사물함 |
| 지면·도로 | 이끼·진흙·재·석재 지면. 지면은 5×5 타일을 조립한 480단위 청크, 도로는 반복 UV의 석재 메시 |
| 자연·전장 폐허 | 나무 3종·바위·고사리·쓰러진 통나무·외계 포자, 반쪽 벽·기둥·잔해. 마을 사이 사냥 통로와 주요 진입로 확보 |
| 보급품·통신 거점 | 의료 상자/나무 상자/사물함/드럼통, 발전기·파이프·등불을 조립한 중계기 |
| 지역 이동 | 제공 키트에 항공기가 없어 산업 부품을 조립한 수송 관문과 셰이더 에너지 장막 사용. 기존 E 출격·귀환과 진행도 공유 유지 |

5개 마을, 각 20명, 총 100명 NPC, 마을 사이 100마리·빠른 재생성, 기존 JSON 모니터 ID와 조회 기능을 유지한다. 두 번째 주거동은 중앙 남북 도로를 막지 않도록 동쪽으로 옮겼으며 주민 근무지도 함께 옮겼다. 건물 본체와 외부 장비의 충돌 범위를 설정하고 울타리의 주요 진입부를 열어 둔다. 자연물의 몸통·바위에는 제한적인 충돌체를 둔다.

## 캐시와 배포

- `SimpleGame/Tools/PrepareResourceMeshes.py`는 Python 표준 라이브러리만 사용한다. GLB 버퍼·계층·바인드 변환·재질·스킨·애니메이션을 읽어 `Resource/LowPoly_Blender_Kit/Runtime/meshes.bin`과 `manifest.json`을 만든다. 원본 자산은 수정하지 않는다.
- 원본 57종과 조립 결과 13종, 총 70개 메시를 공유한다. 사람/몬스터 11종의 18개 클립, 총 198개를 30fps 행렬 팔레트로 보존한다. 문은 현재 건물의 정적 닫힌 바인드 자세로 사용하며 열기·닫기는 아직 상호작용에 연결하지 않는다.
- 게임은 캐시와 24개 재질 PNG만 읽고 GPU에 한 번 올린다. 두 월드와 모든 Actor가 같은 데이터를 사용한다. 런타임 GLB 해석·Blender 실행·동적 메시 재생성을 하지 않는다.
- 일반 솔루션 빌드의 복사 단계가 실행 파일 옆 `Resource/LowPoly_Blender_Kit/Runtime`, `Textures`를 갱신한다. Blender·Python을 빌드 필수 도구로 추가하지 않았다. 준비된 캐시는 저장소에 포함해야 한다.
- 자산 변경 시 `python Tools/PrepareResourceMeshes.py`, 확인은 `python Tools/PrepareResourceMeshes.py --check`를 SimpleGame 폴더에서 실행한다. 원본·변환 도구·캐시 SHA-256을 비교해 오래된 캐시를 검출한다. 재생성 후 품질 해시도 의도적으로 갱신한다.
- 캐시/텍스처 로딩 실패 시 콘솔 원인과 초기화 오류를 표시한다. 조용히 예전 도형·스프라이트로 돌아가지 않는다.

## 렌더링과 관측

고정 쿼터뷰 좌표계를 유지한 실시간 3D 투영·깊이 판정을 사용한다. GPU가 보간한 본 행렬로 조립 파츠를 움직인다. 확산색은 sRGB, 노멀·거칠기는 선형 배열 텍스처로 처리하며 반복 UV·밉맵·지원 시 비등방성 필터를 사용한다. 재질별 조명과 금속 반사, 방향성 투영 그림자·접지 그림자, 전경 가림 완화, 식생 흔들림·젖은 지면 물결·불꽃·연기·관문 효과를 적용한다. 그림자는 스텐실로 같은 물체의 면 중복을 제한한다. 기존 1280×800/HDR/최대 4x MSAA/블룸 6패스를 유지한다.

Actor와 SceneGraph의 소유권·부모 위치·컬링·순서를 유지한다. 조립형 시설의 내부 삼각형은 GPU 데이터이고 개별 배치 객체의 소유권을 따로 만들지 않는다. 타일별 GPU 제출 대신 청크와 시설 조립 캐시를 공유하며, 정점과 애니메이션은 정적으로 업로드한다. 메시의 본체·그림자 제출도 기존 `SubmitTriangles()`에서 실제 Draw Call로 센다.

새 계측: `resource.load_gpu_cache`, `resource.draw_mesh`, `resource.cache_vertex_count`, `resource.cache_gpu_bytes`, `resource.cache_model_count`, `resource.visible_mesh_count`, `resource.load_failure_count`, `resource.missing_mesh_count`. 기존 프레임/GPU/충돌/AI/전송 계측과 함께 본다.

## 검증 범위

`Tests/test_resource_meshes.py`의 5개 데이터 검사는 원본 해시·캐시 전체 길이·정점과 본/클립 범위·유한 수치·GPU 방식으로 적용한 바인드 자세의 GLB 경계 일치·역할별 자산·실제 보행 행렬 변화를 확인한다. 이 검사는 게임 실행 없이 수행했다.

`RendererBatchTests`에는 메시 ↔ 기존 배치 ↔ 관문 효과 전환을, `GamePerformanceTests`에는 새 마을 장면 측정을 추가했다. **C++ 빌드·게임·GL 검사 실행은 사용자가 수행한다.** 예전 PNG 장면의 FPS와 `QualityReference.zip`은 현재 메시 경로를 승인한 결과가 아니다. 새 실행 화면과 Release x64의 프레임 중앙값/p95/p99/최대 및 Draw Call을 확인하기 전에는 60FPS 달성·동등 화질을 단정하지 않는다.
