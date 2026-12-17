# JellyGame-OpenGL

Unity로 제작한 JellyGame을 C++17로 이식하는 프로젝트입니다. Windows x64는 GLFW와 OpenGL 3.3 Core를 사용하고, Android는 SDL3와 Vulkan을 사용합니다. 두 앱은 게임 규칙·맵·UI·오디오 데이터와 C++ 런타임을 공유합니다. [소스 구조](docs/컴파일_소스_분석_보고서.md) · [파일별 상세 분석](docs/컴파일_소스_상세_분석.md) · [이식 계획](docs/소스_이식_계획.md)

## 현재 개발 상태

Windows와 Android에서 기본 싱글플레이의 타이틀, 전체 맵, 성공·실패와 재시작이 연결되어 있습니다. 11단계 구현을 Windows Release와 Android 10·17 에뮬레이터에서 검증했고, 갤럭시 S22 ARM64 계측 빌드에서도 화면·조작과 결과·재시작을 확인했습니다. S22의 전체 맵 재생에서는 Windows와 다른 흡수 이벤트와 점수가 재현됐습니다. 저사양 ARM64 실기기 성능 검증과 12단계 배포 검증이 남아 있습니다. 무한 시간·무한 스테이지·멀티플레이어 .io 모드는 확장 계획에 있습니다. [이식 진행 상황](docs/소스_이식_계획.md#현재-진행-상황) · [S22 실기기 검증](docs/11단계_재개_기록.md#2026-12-07-갤럭시-s22-실기기-검증) · [확장 계획](docs/게임_시스템_확장_계획.md)

## VS Code에서 구성 및 빌드

Visual Studio 2022의 **C++를 사용한 데스크톱 개발**, CMake 및 vcpkg를 설치하고 `VCPKG_ROOT`를 vcpkg 설치 폴더로 설정합니다. VS Code에서 프로젝트 폴더를 열고 CMake Tools 명령 **CMake: Select Configure Preset**에서 **Visual Studio 2022 x64**를, **CMake: Select Build Preset**에서 **Visual Studio 2022 x64 Release**를 선택합니다. PC별 vcpkg 또는 CMake 경로는 Git에서 제외하는 `CMakeUserPresets.json`에서 설정할 수 있습니다.

```powershell
cmake --preset vs2022-x64
cmake --build --preset vs2022-x64-release
```

프리셋의 출력 폴더는 `build/vs2022-x64`입니다. `build` 아래에는 Unity 실행용 데이터와 비교 이미지도 들어 있으므로, VS Code에서 전체 `build` 폴더를 지우는 메뉴를 실행하기 전에 대상 경로를 확인합니다.

Windows 기본 구성은 PhysX를 사용합니다. Android와 같은 Jolt 구성은 `JELLYGAME_USE_JOLT=ON`으로 빌드하고, 전체 맵 재생 테스트를 등록하려면 `JELLYGAME_STAGE9_CONTENT`에 `play.json`이 있는 콘텐츠 폴더를 설정합니다. [Jolt 구성과 검증](docs/9단계_검증_기록.md#다시-실행하는-방법)

## Android 앱 빌드와 검증

Android 앱은 API 29 이상과 Vulkan 1.1을 요구하며, 게임 실행용 ARM64와 에뮬레이터용 x86_64를 빌드할 수 있습니다. APK에는 공용 맵·UI·오디오와 Android용 SPIR-V 셰이더가 함께 들어갑니다. [SDK 준비 및 APK 빌드](android/stage7/README.md) · [Android 10·17 에뮬레이터 검증](docs/11단계_재개_기록.md#android-가상-기기-검증)

[모바일 발열 해소 계획](docs/모바일_발열_해소_계획.md)에 수동 30 FPS와 선택형 자동 성능 조절을 반영했습니다.

- 12월 15~16일 S22에서 Unity와 C++ Vulkan을 빌드별 20분씩 Lv.1 시작 위치 2회, 자연 성장 3회 비교했습니다. [12월 17일 로그 재분석](docs/S22_기준_계측과_성장_검증_기록.md#12월-17일-자연-성장-로그-재분석)에서 C++ 자연 성장 2·3회차 후반의 표시율 하락은 Lv.2에서 두드러졌습니다. [지속 발열과 표시 지연의 원인 후보](docs/모바일_발열_해소_계획.md#s22-vulkan-발열-및-표시-지연-원인-후보)는 아직 검증 중입니다.
- S8에서는 API 28·Vulkan 1.0 시험 APK로 게임 진입·재시작과 수동 30·60 FPS 단기 성능을 확인했습니다.

[S22 Lv.1 2회차](docs/S22_기준_계측과_성장_검증_기록.md#12월-16일-s22-lv1-시작-위치-20분-비교-2회차) · [자연 성장 3회 종합](docs/S22_기준_계측과_성장_검증_기록.md#s22-lv2-자연-성장-13회차-종합) · [S8 단기 계측](docs/S8_실기기_호환성_조사.md#12월-14일과-15일-s8-vulkan-단기-계측) · [기기별 비교 계측 계획](docs/모바일_비교_계측_계획.md)

루트의 `Simulation.zip`은 5단계 당시의 Windows 산출물입니다. 현재 Windows 빌드는 위 프리셋으로 생성합니다. 11단계 Android 시험 APK와 검증 로그는 시험 환경의 로컬 `build/` 산출물입니다. [11단계 검증 기록과 시험 APK](docs/11단계_재개_기록.md#android-빌드)

## 5단계 타이틀과 게임 실행

저장소 루트의 PowerShell에서 실행합니다.

```powershell
$exe = '.\build\vs2022-x64\Release\JellyGameOpenGL.exe'
$data = '.\build\unity-export\Stage 4 화면'
& $exe --stage5-play $data
```

아무 키로 로딩을 시작하고, 메인 메뉴에서 **Start**를 클릭합니다. 프롤로그 그림 세 장이 각각 멈춘 뒤 키를 한 번씩 누르면 게임이 시작됩니다. 게임에서 `Esc`로 설정을 열고 닫거나 우측의 물음표로 도움말을 열 수 있습니다. 설정과 결과에서 **다시 하기**를 누르면 새 판이 시작됩니다. 게임이나 결과에서 `Tab`을 누르면 **타이틀로**와 **게임 종료** 메뉴가 열립니다.

실행 파일 옆에 5단계까지 추출한 데이터를 `content` 폴더로 두면 실행 인수 없이 타이틀로 들어갑니다. 개발 폴더에서도 기존 추출 위치를 자동으로 찾습니다. [5단계 에셋 생성 및 검증](tools/unity-export/README.md#5단계-화면과-오디오)

## 4단계 게임 화면 실행

저장소 루트의 PowerShell에서 실행합니다.

```powershell
$exe = '.\build\vs2022-x64\Release\JellyGameOpenGL.exe'
$data = '.\build\unity-export\Stage 4 화면'
& $exe --stage4-play $data
```

2단계의 조작 키에 더해 `F6`으로 직교·원근 투영을 전환하고, `F8`으로 렌즈 왜곡을 미리 볼 수 있습니다. 고정 카메라 비교 화면은 `--view idle --capture <PNG 경로>`로 저장하며, 같은 폴더에 `*.minimap.png`를 함께 생성합니다. [원본 Unity 데이터 추출과 화면 비교](tools/unity-export/README.md#4단계-게임-화면)

## 3단계 전체 맵 실행

저장소 루트에서 다음 명령을 실행합니다.

```powershell
$exe = '.\build\vs2022-x64\Release\JellyGameOpenGL.exe'
$data = '.\build\unity-export\Stage 3 전체 맵'
& $exe --stage3-play $data
```

아래 2단계와 같은 키로 조작합니다. 전체 맵에서는 젤리가 순찰·배회하고, 네 소환기가 주기적으로 젤리를 생성합니다. `--trace <CSV 경로>`를 주면 순찰·배회, 소환, 환경 접촉과 흡수 이벤트를 기록합니다. 전체 맵 데이터 생성 및 자동 검증은 [Unity 에셋 내보내기](tools/unity-export/README.md#3단계-전체-맵)에 있습니다.

## 2단계 플레이 실행

저장소 루트에서 다음 명령을 실행합니다.

```powershell
$exe = '.\build\vs2022-x64\Release\JellyGameOpenGL.exe'
$data = '.\build\unity-export\Stage 2 플레이'
& $exe --stage2-play $data
```

| 입력 | 동작 |
| --- | --- |
| `WASD` 또는 방향키 | 카메라 기준으로 이동합니다. |
| `Space` | 점프합니다. 젤리와 부딪히면 흡수를 시작합니다. |
| `P` | 일시정지 또는 재개합니다. |
| `R`, 숫자 `1`∼`5` | 원본의 색·레벨 리셋과 레벨 지정 경로를 실행합니다. |
| `O` | 테스트 입력입니다. 저울이 읽는 색과 레벨을 목표값으로 설정합니다. |
| `Enter`, `F5`, `Esc` | 결과에서 재시작, 즉시 재시작, 창 닫기에 사용합니다. |

저울을 직접 시험하려면 `& $exe --stage2-play $data --checkpoint scale`로 실행한 뒤 저울 위에서 `O`를 누릅니다. `--trace <CSV 경로>`로 이벤트를 기록할 수 있습니다.

## 저울 클리어 판정

저울판이 끝까지 눌리고 플레이어가 접촉을 유지하는 동안, 판정 색과 현재 레벨이 목표 색 및 목표 레벨과 동시에 일치하면 성공합니다. 목표에 도달한 뒤 색이나 레벨이 바뀌면 저울은 갱신된 값을 사용합니다. 성공 판정 시점의 경과 시간이 120초 이하면 별 3개, 초과하면 별 2개입니다.

일반적인 색 변화에서는 약 0.5초의 보간이 끝난 다음 업데이트에 판정 색이 갱신됩니다. 그전에는 HUD나 모델에 보이는 색과 저울이 읽는 색이 다를 수 있습니다. 흰 젤리를 흡수하면 판정 색이 즉시 흰색으로 초기화됩니다.

`O`는 저울 밖에서도 판정 색과 현재 레벨을 목표값으로 설정합니다. 이 입력으로 바뀐 값은 다음 색·레벨 갱신이나 세션 초기화 전까지 판정에 쓰일 수 있습니다. `O`를 눌러도 모델의 색과 크기는 직접 바뀌지 않습니다. [Unity 기준 빌드 기록](docs/Unity_기준_빌드_기록.md)

## 1단계 테스트 씬 실행

Unity 샘플 데이터를 내보내고 Windows x64 Release를 빌드한 뒤 저장소 루트에서 실행합니다.

```powershell
& '.\build\vs2022-x64\Release\JellyGameOpenGL.exe' --stage1-sample '.\build\unity-export\Stage 1 데이터'
```

테스트 씬에서 `P`는 게임 시계를 일시정지하거나 재개하고, `Esc`는 창을 닫습니다. 추출·빌드·검증 명령은 [Unity 에셋 내보내기](tools/unity-export/README.md)에 있습니다.
