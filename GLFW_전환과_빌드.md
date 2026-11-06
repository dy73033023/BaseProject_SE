# GLFW 전환과 Windows 빌드

2026-11-06. 대상은 사용자가 지정한 **Windows의 다른 PC·Visual Studio 환경**이다. 게임 창과 이벤트 루프를 GLFW 3.4로 전환하고, GLFW/GLEW 소스·한글 대체 폰트·라이선스를 저장소에 포함했다. 의존성 다운로드와 사전 설치는 빌드 과정에 없다.

## 기존 솔루션

`BaseProject_SE/SimpleGame.sln`을 Visual Studio에서 연다. **C++를 사용한 데스크톱 개발**과 **Windows 10/11 SDK**가 설치되어 있어야 한다. 설치된 Visual Studio의 기본 C++ 도구 집합을 사용하므로 v143만을 강제하지 않는다. Debug/Release 및 Win32/x64 네 구성을 유지한다. 기본 권장 구성은 Release x64다.

일반 솔루션 빌드가 GLFW Win32/common 소스 21개, GLEW 소스 1개를 함께 컴파일한다. 벤더 C 파일은 C++ 미리 컴파일된 헤더를 사용하지 않는다. GLFW/GLEW와 VC 런타임을 정적으로 연결하므로 별도 DLL 다운로드 또는 VC 재배포 패키지 설치가 필요하지 않도록 구성했다. 기존 Dependencies의 사전 빌드 LIB/DLL은 사용하지 않는다.

실행 파일 옆에 기존 Resource 캐시·텍스처, Assets, 한글 폰트와 라이선스, 로컬 모니터를 자동 복사한다. 다른 PC에 실행 결과를 전달할 때는 exe와 이 폴더들을 함께 전달한다. OpenGL 3.3을 지원하는 그래픽 드라이버는 필요하다. 모니터 자동 실행에는 기존과 같이 Python 3.9 이상이 필요하며, Python이 없어도 게임 자체는 실행할 수 있다.

## CMake

CMake 3.21 이상과 MSVC 도구를 사용한다. 최신 Visual Studio에서는 해당 버전에 포함된 CMake 사용을 권장한다. 저장소 루트에서 다음 순서로 빌드한다.

```powershell
cmake -S . -B out/build/windows -A x64
cmake --build out/build/windows --config Release
```

기본 Visual Studio 생성기의 결과는 `out/build/windows/bin/Release/SimpleGame.exe`다. Debug는 마지막 인자를 `Debug`로 바꾼다. x86은 다른 빌드 폴더에서 `-A Win32`를 사용한다. `CMakePresets.json`의 windows 프리셋도 제공한다. Ninja를 사용하려면 MSVC 개발자 명령 프롬프트에서 `-G Ninja -DCMAKE_BUILD_TYPE=Release`를 사용하고 `-A`를 생략한다. 두 생성기의 빌드 폴더는 분리한다.

GLFW/GLEW를 모두 소스에서 정적으로 빌드하고 Release 링크 최적화를 활성화한다. 기존 솔루션과 동일하게 Debug에서도 Renderer·SceneGraph 등 핵심 처리 파일을 최적화한다. 공용 리소스 복사는 한 타깃에서 수행해 여러 검사 프로그램의 병렬 빌드가 같은 파일에 동시에 쓰지 않게 했다.

## 입력·폰트·프레임 처리

- OpenGL 3.3 Core, 1280×800 내부 화면, HDR/최대 4x MSAA/블룸, 75% 카메라, 셰이더와 게임 규칙을 유지한다. 창 기본 프레임버퍼는 별도 MSAA를 중첩하지 않으며 기존 Renderer의 버퍼를 사용한다.
- 키 이벤트를 기존 게임의 ASCII 식별자로 변환한다. Shift/한영 입력 상태에 의존하는 문자 입력 대신 물리 키 이벤트를 사용하고 키 반복은 무시한다. 마우스 버튼 번호도 기존 규칙에 맞춘다.
- 커서의 창 좌표를 실제 프레임버퍼 픽셀로 변환한 뒤 기존 레터박스 좌표 변환을 적용한다. 100/125/150/200% 배율과 모니터 이동·창 크기 변경에 대응한다. 포커스 전환과 최소화 때 입력을 비우고 시간 기준을 재설정한다.
- 기존 50ms 시간 제한, 20ms 이하 분할 시뮬레이션, VSync, 미지원 시 16.667ms 소프트웨어 제한과 숨김 창 대기, 계측 이름을 유지한다. GLFW 이벤트 대기를 사용해 제한 대기 중에도 입력 이벤트를 처리한다. 실제 VSync 상태는 WGL 질의로 확인하고 `vsync_confirmed`로 기록한다.
- 한글 글자는 기존 Windows GDI 텍스처/22px 맑은 고딕/30px 텍스처 높이/256개 캐시를 유지한다. 폰트 핸들은 Renderer당 한 번 생성해 재사용한다. 기본 폰트의 한글 글리프가 없으면 동봉한 나눔고딕을 프로세스 전용으로 등록한다. 이 경우 폰트 모양과 글자 폭은 달라질 수 있다. 시스템 폰트 설치·변경은 하지 않는다. 사용한 폰트는 `text.font_family` 메타데이터로 남긴다.
- 모니터 창 배치에는 GLFW가 제공하는 실제 Win32 HWND를 전달한다. 종료 시 모니터와 GPU 자원을 먼저 정리하고 그 뒤 GLFW 창/컨텍스트를 파괴한다.

## 검증과 사용자 실행 확인

2026-11-06 사용자 빌드 오류 보고 후 실제 컴파일·링크로 확인했다. 원인은 솔루션의 공통 전처리 정의 `GLFW_INCLUDE_NONE`이 GLFW 자체 C 소스에도 전달된 것이었다. GLFW는 이 경우 `internal.h`에서 C1189 오류로 빌드를 중단한다. 공통 정의에서 이 옵션을 제거하고 게임 소비자 헤더/타깃에만 유지했다. CMake의 벤더 C 컴파일도 UTF-8로 통일해 한국어 코드 페이지에서 발생한 C4819 경고를 방지했다. 벤더 원본은 변경하지 않았다.

확인 결과:

- 기존 솔루션 Debug/Release × Win32/x64 네 구성 모두 컴파일·링크 성공.
- CMake x64 Release의 SimpleGame 및 WindowInputTests 빌드 성공.
- CTest WindowInputTests 실행 성공: ASCII 키 매핑과 100/125/150/200% 배율의 커서 변환 검사.
- x64 Debug/Release 실행 폴더의 Resource 캐시, 한글 폰트, 라이선스 배포 확인.
- Release x64 실행 파일의 PE 의존성 확인: Windows 시스템 DLL만 연결되며 GLFW/GLEW/FreeGLUT DLL과 VC 런타임 DLL을 요구하지 않는다.
- 의존성 원본 1,694개 파일, 폰트/라이선스 2개, GLEW 헤더 일치, 벤더 C 파일 22개, 기존 시각 자산 해시 30개 확인.
- 검증 도구에 GLFW 소비자 헤더 옵션이 벤더 컴파일 정의로 유입되지 않도록 검사 추가.

빌드 확인은 Visual Studio 2026 / MSVC v145 / Windows SDK 10.0.26100.0에서 수행했다. 기존 코드의 C4244 숫자 변환 경고는 남아 있으며 오류는 아니다. 제한된 도구 실행 환경에서는 Windows PDB 서버 연결이 LNK1101로 실패했으나 일반 빌드 실행 환경에서는 같은 설정으로 링크에 성공했다. 이를 피하려고 디버그 정보나 최적화 설정을 끄지는 않았다.

게임 실행·숨김 GL 렌더링 검사·화면/FPS 비교는 수행하지 않았다. 이 결과는 빌드와 입력 변환 검증이며 실제 출력 동등성/성능 승인과 구분한다. `SimpleGame/Tests/RunChecks.cmd`는 CMake로 검사 프로그램을 빌드하고, `RunChecks.cmd performance [출력접두사] [debug]`는 고정 시간 간격 게임 검사와 성능 캡처를 실행한다. 전체 게임과 GPU 검사는 사용자 확인 대상으로 남긴다.

게임을 실행하지 않는 파일 검사 명령은 `python BaseProject_SE/SimpleGame/Tools/VerifyBundledDependencies.py`다. 새 PC에서 빌드/실행 문제가 있으면 위 검사와 해당 환경의 빌드 로그를 기준으로 확인한다.

공식 참고: [GLFW 3.4 창 API](https://www.glfw.org/docs/3.4/group__window.html), [GLFW 입력 가이드](https://www.glfw.org/docs/latest/input), [GLEW 소스 릴리스](https://github.com/nigels-com/glew/releases/tag/glew-2.1.0), [나눔고딕 원본/라이선스](https://github.com/google/fonts/tree/main/ofl/nanumgothic).
