# 카다쿠 변경 · 오픈월드 RPG

Windows / C++ / GLFW / OpenGL 기반 쿼터뷰 2.5D 게임입니다. 타이투스로 다섯 마을을 탐험하고 수송 관문을 통해 티라니드 전장으로 출격합니다.

## 실행

1. Visual Studio에서 `BaseProject_SE/SimpleGame.sln`을 엽니다.
2. **C++를 사용한 데스크톱 개발**과 Windows SDK가 설치된 환경에서 **x64 / Release**를 선택합니다.
3. `SimpleGame`을 시작 프로젝트로 지정하고 Ctrl+F5로 실행합니다.

GLFW·GLEW는 동봉 소스로 정적 빌드합니다. 캐시된 메시·재질·폰트·라이선스와 모니터 파일은 빌드 시 실행 파일 옆으로 복사합니다. 외부 게임용 DLL을 별도로 내려받을 필요가 없습니다. 상세 환경과 CMake 경로는 [빌드 안내](GLFW_전환과_빌드.md)를 참고하십시오.

NPC 웹 모니터의 자동 실행에는 Python 3.9 이상과 Edge 또는 Chrome이 필요합니다. 모니터 실행 문제는 [모니터 안내](Monitor/README.md)를 참고하십시오.

## 처음 플레이할 때

- WASD 이동, 마우스 조준·좌클릭 사격, F 근접, C 패링, Space 회피, G 수류탄, R 재장전입니다.
- E로 주민 대화·보급품 회수·통신 복구·수송 관문을 이용합니다. 마을의 경비병·정찰병·기술병에게 의뢰를 받습니다.
- T는 목표 추적, Tab/J는 의뢰 수첩, I는 능력치, M은 지도입니다. 지도 내부 V는 주변 상세 보기이며 1~5는 개방한 마을로 빠른 이동입니다.
- 안전 마을에서 B로 제작·휴식, F5로 기록, F9로 복원합니다. 전장과 황야에서는 기록/복원할 수 없습니다.
- 전장에서 통신을 복구한 뒤 다시 E를 누르면 선택형 거점 방어를 시작합니다. 제한 60초 안에 범위 유지 30초와 적 6마리 처치를 달성하십시오.

키별 상세 설명과 우선순위는 [게임 조작 가이드](게임_조작_가이드.txt)를 참고하십시오.

## 기록과 구현 범위

기록은 `%LOCALAPPDATA%/KadakuRPG/checkpoint-v1.dat`에 저장됩니다. 내부 형식은 2이며 기존 형식 1도 읽습니다. 성장·소지품·의뢰·마을 발견·거점/일회성 상자/방어 완료 이력을 보존합니다. 몬스터·드롭·주민 행동·진행 중 방어 타이머의 전체 월드 스냅샷은 아닙니다. 손상 기록은 자동 덮어쓰지 않으며 백업 복구를 시도합니다.

현재 범위는 다섯 마을/100명 NPC, 연결 사냥터의 약 100마리 재생성, 별도 공세 전장, 세 의뢰와 반복 토벌, 거점 방어, 성장·제작·탐험·읽기 전용 웹 관측입니다. 전체 원작 캠페인·보스·장비 교체·엔딩은 아직 구현 완료가 아닙니다. 상세 내용과 측정 한계는 [개발계획](오픈월드_RPG_개발계획.md)에 기록합니다.

## 검수

저장소 루트에서 다음 명령은 CMake Release x64 빌드와 실제 OpenGL/플레이 상태를 포함한 전체 CTest를 실행합니다. CMake가 포함된 Visual Studio 환경이 필요하며 GPU/드라이버를 사용합니다. 검사 중 실제 사용자 기록 대신 임시 기록을 사용합니다.

```bat
BaseProject_SE\SimpleGame\Tests\RunChecks.cmd all
```

게임 실행 없이 소스/에셋과 모니터를 검사하려면 다음 명령을 사용합니다. Node.js는 모니터 JavaScript 검사에만 필요합니다.

```bat
python BaseProject_SE/SimpleGame/Tools/VerifyBundledDependencies.py
python BaseProject_SE/SimpleGame/Tests/test_resource_meshes.py -v
python -m unittest discover -s Monitor -p "test_*.py"
node Monitor/test_npc_view.js
```

`Release`는 검증된 결과를 통합하는 브랜치입니다. 후속 수정은 개발 브랜치에서 빌드·검사한 뒤 병합합니다. 빌드 산출물·프로파일·로컬 기록과 브라우저 상태는 소스 커밋에 포함하지 않습니다.
