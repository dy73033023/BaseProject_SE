# 소스 포함 의존성

- GLFW 3.4: `glfw-3.4/`, 공식 소스 ZIP 전체, zlib/libpng 라이선스 (`LICENSE.md`).
- GLEW 2.1.0: `glew-2.1.0/`, 공식 생성 완료 소스 ZIP 전체, `LICENSE.txt`의 각 구성요소 라이선스. 기존 `Dependencies/glew.h`와 이 버전의 공개 헤더는 바이트 단위로 동일하다. `auto` 생성기를 실행하거나 시스템에 Python/Perl을 설치할 필요 없이 `src/glew.c`를 컴파일한다.
- 나눔고딕 Regular: `../Assets/Fonts/`, Google Fonts 제공 파일과 SIL OFL 라이선스. 맑은 고딕이 없는 PC의 한글 표시용이다.

공식 다운로드 URL, 다운로드한 ZIP의 SHA-256, 포함 파일별 SHA-256은 `dependencies.lock.json`에 기록한다. ZIP은 저장소에 중복 보관하지 않는다. 소스 디렉터리의 파일은 개정하지 않았으며 원본 라이선스를 보존한다. Git 줄바꿈 변환도 적용하지 않는다.

게임 빌드는 GLFW의 Win32/common C 파일 21개와 GLEW C 파일 1개를 소스에서 컴파일한다. 기존 솔루션은 `Build/VendorSources.props`, CMake는 GLFW의 원본 CMake 설정과 GLEW 정적 타깃을 사용한다. `freeglut.dll`, `glfw3.dll`, `glew32.dll` 및 기존 사전 빌드 `.lib`를 연결하지 않는다. VC 런타임도 `/MT` 또는 `/MTd`로 통일한다. Windows의 시스템 DLL과 OpenGL 드라이버는 운영체제가 제공한다.

검사: SimpleGame 폴더에서 `python Tools/VerifyBundledDependencies.py`. 이 명령은 파일/프로젝트/품질 해시만 검사하며 빌드하거나 창을 열지 않는다. 실행 파일 배포 시 GLFW/GLEW 라이선스와 `Assets/Fonts/OFL.txt`도 함께 복사한다.
