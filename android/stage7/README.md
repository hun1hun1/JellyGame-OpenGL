# Android 앱 빌드와 검증

현재 앱은 Windows와 공용 맵·UI·오디오 에셋 및 게임 런타임을 사용합니다. SDL GPU Vulkan과 Jolt에서 타이틀부터 결과까지 실행합니다. Android 10(API 29) 이상과 Vulkan 1.1이 필요합니다. 왼쪽 스틱과 오른쪽 점프 버튼을 함께 사용할 수 있으며, 화면을 벗어나거나 운영체제에서 취소한 터치는 해제됩니다. Android 뒤로 가기는 플레이 중 설정을 열고, 설정과 결과 화면에서는 타이틀 복귀 메뉴를 엽니다. [Android 파일별 분석](../../docs/컴파일_소스_상세_분석.md#android-앱과-물리-비교-씬)

11단계에서 Android 17의 서명된 Release 시험 APK와 Android 10의 Profiling APK를 x86_64 에뮬레이터에서 검증했습니다. 갤럭시 S22에서는 Release 시험 APK 설치와 ARM64 계측 빌드의 실행을 확인했고, 고정 입력 재생에서 Windows Jolt와 점수 차이가 재현됐습니다. 저사양 ARM64 기기 성능과 배포 AAB는 별도 검증 범위입니다. [에뮬레이터 검증](../../docs/11단계_재개_기록.md#android-가상-기기-검증) · [S22 실기기 검증](../../docs/11단계_재개_기록.md#2026-12-07-갤럭시-s22-실기기-검증) · [배포 검증 범위](../../docs/소스_이식_계획.md#12단계--플랫폼별-배포와-최종-대조)

## 개발 APK 빌드

Android SDK 플랫폼 36, Build Tools 36.0.0, NDK `30.0.16248370`, CMake와 Ninja, JDK 17이 필요합니다. `Build.ps1`은 고정 버전의 SDL3·miniaudio·nlohmann/json·GLM·Jolt·RecastNavigation·Gradle을 내려받아 해시를 검사하고 `assembleDebug`를 실행합니다. 기본 APK 경로는 기존 이름인 `build/stage10/JellyGameAndroidStage10-debug.apk`입니다. `-OutputApk`로 경로를 지정할 수 있습니다. 기본 ABI는 `x86_64,arm64-v8a`이며 `-Abis`로 선택합니다.

저장소 루트의 PowerShell에서 실행합니다. `-Content`에는 전체 맵의 `play.json`, `presentation.json`, `map-assets.json`과 참조 에셋을 포함하는 4·5단계 내보내기 폴더를 지정합니다. 아래 예시는 현재 내보내기 절차의 출력 폴더를 사용합니다. `-Content`를 생략하면 스크립트는 로컬 6단계 패키지의 `build/stage6-20261203/release-package/content`를 찾습니다. [콘텐츠 생성 방법](../../tools/unity-export/README.md#5단계-화면과-오디오)

```powershell
$contentPath = (Resolve-Path 'build/unity-export/Stage 4 화면').Path
& .\android\stage7\Build.ps1 -JavaHome 'C:\Program Files\Java\jdk-17' -Content $contentPath
```

한글 경로에서 네이티브 빌드가 실패하는 환경에서는 CMake·Ninja 실행 파일의 디렉터리와 영문 출력 경로를 지정합니다. 이 저장소의 검증 PC에서는 CMake 4.4.5·Ninja 1.13.2 경로와 영문 출력 경로를 사용했습니다. Java가 공식 Maven 저장소의 TLS 연결에 실패하는 환경에서는 Windows 인증서 저장소를 이 빌드 프로세스에만 적용하는 `-UseWindowsTrustStore`를 사용할 수 있습니다.

```powershell
& .\android\stage7\Build.ps1 -JavaHome $javaHome -Content $contentPath -CMakeVersion '4.4.5' `
    -CMakeBin $cmakeBin -NinjaBin $ninjaBin -NativeBuildDir 'C:\temp\JellyGame-android' `
    -UseWindowsTrustStore
```

실행 후 `STAGE10`과 `JellyGameAudio` 로그에서 화면·입력·오디오 및 앱 상태를 확인할 수 있습니다.

```powershell
adb -s $device install -r .\build\stage10\JellyGameAndroidStage10-debug.apk
adb -s $device shell am start -W -n com.jellygame.stage7/.JellyGameActivity
adb -s $device logcat -d 'SDL/APP:V' 'JellyGameAudio:V' 'AndroidRuntime:E' '*:S'
```

앱에 포커스가 있을 때 `Y`를 누르면 고정 입력을 별도 게임 세션에 재생합니다. `STAGE9 replay complete` 로그가 나온 뒤 앱 내부의 CSV를 읽을 수 있습니다.

```powershell
adb -s $device shell input keyevent KEYCODE_Y
adb -s $device shell run-as com.jellygame.stage7 cat files/stage9-replay.csv
```

`F6`은 원본 오디오 클립과 믹서를 검사하고, `F9`은 현재 프레임을 `files/stage10-capture.png`에 저장합니다. 검증 앱을 실행하기 전에 앱 전용 `files/mute-test-audio`를 만들면 앱 오디오만 음소거되고 첫 게임의 목표 시드가 Windows 기준 캡처와 맞춰집니다. 이 상태에서 `F7`은 시간 초과, `F8`은 저울 체크포인트를 사용해 결과 화면을 시험합니다. 앱 내부 파일을 `run-as`로 읽거나 생성하는 명령은 Debug 또는 Profiling에서 실행하며, Profiling 패키지 ID에는 `.profile`이 붙습니다.

## Release와 Profiling APK

`Build.ps1`이 준비한 Gradle·SDL3 등 공용 의존성을 사용합니다. 아래는 JDK 17과 SDK 루트, 검증에 사용한 CMake 4.4.5·Ninja 1.13.2의 실행 폴더를 변수에 지정한 뒤 저장소 루트에서 실행하는 예입니다.

```powershell
$env:JAVA_HOME = $javaHome
$env:ANDROID_HOME = $androidSdk
$env:GRADLE_USER_HOME = (Resolve-Path 'build/stage7/gradle-cache').Path
$env:PATH = "$cmakeBin;$ninjaBin;$env:PATH"
$contentPath = (Resolve-Path 'build/unity-export/Stage 4 화면').Path
$androidOutput = 'C:\temp\JellyGame-android'

& '.\build\stage7\gradle-9.6.0\bin\gradle.bat' -p android/stage7 `
    :app:assembleRelease :app:assembleProfiling `
    "-Pstage7Content=$contentPath" "-Pstage7NativeBuildDir=$androidOutput" `
    '-Pstage7CMake=4.4.5' '-Pandroid.overridePathCheck=true'
```

위 구성에서 출력은 `$androidOutput/app/outputs/apk/` 아래에 생성됩니다. Release는 서명 전 APK이며, Profiling은 디버그 키로 서명된 계측 APK입니다. 의존성이 모두 캐시된 검증 환경에서는 Gradle에 `--offline`을 추가했습니다. 시험 APK의 서명·정렬 및 가상 기기 결과는 11단계 기록에 있습니다. [최신 시험 산출물](../../docs/11단계_재개_기록.md#android-빌드)

## 그래픽 옵션

메인 메뉴의 옵션 또는 게임 중 설정에서 **그래픽**을 열 수 있습니다. 품질 상·중·하는 메인 3D 렌더링 해상도의 100%·80%·60%를 선택합니다. HUD와 글자는 화면 해상도로 그립니다. 최대 프레임은 60 FPS가 기본이며, 120 Hz 모드를 지원하는 화면에서 120 FPS를 선택할 수 있습니다. 선택은 앱 재실행 후에도 유지됩니다. 실행 중 지속 부하나 열 상태에 따라 적용 해상도나 프레임 제한이 낮아질 수 있으며, 30 FPS 적용 시 게임 업데이트를 두 번으로 나눕니다. [성능 정책](../../docs/컴파일_소스_상세/src/AndroidPerformancePolicy.h.md) · [30·60 FPS 판정 검사](../../docs/컴파일_소스_상세/tests/PlaybackCadenceTest.cpp.md)

## Android 프레임 프로파일러

Debug와 Profiling APK에서 화면 하단 중앙의 **PERF**를 누르면 최근 게임 프레임 최대 240개의 FPS, 평균·P95·최대 프레임 시간, 33.3ms 초과 프레임 수, 게임 갱신·렌더링의 CPU 경과 시간, 스왑체인 이미지 대기, 프레임당 고정 갱신 횟수를 표시합니다. 스왑체인 이미지 대기는 CPU 스레드에서 측정합니다. 로딩 시간은 타이틀·플레이 화면의 첫 프레임 제출까지입니다.

앱을 실행하면 내부 저장소의 CSV에 로딩 단계별 시간을 기록합니다. **PERF**가 표시된 상태에서 플레이하면 프레임별 샘플이 추가됩니다. CSV는 앱을 새로 실행할 때 초기화됩니다.

```powershell
adb -s $device exec-out run-as com.jellygame.stage7 cat files/frame-profile.csv > frame-profile.csv
```

### 세부 성능 계측

Gradle의 `:app:assembleProfiling` 타깃은 배포 빌드와 같은 네이티브 최적화 설정(`RelWithDebInfo`)으로 계측 APK를 만듭니다. 패키지 ID는 `com.jellygame.stage7.profile`입니다. **PERF**를 열면 기존 프레임 CSV와 함께 `files/profile-details.csv`에 물리·렌더링 구간의 호출 횟수와 CPU 경과 시간을 저장합니다. 로딩 초기화는 앱 시작부터 기록됩니다. 세부 CSV의 `frame` 값이 0이면 로딩 계측이며, 그 외에는 프레임 CSV의 번호와 일치합니다. 상위 구간과 그 안의 세부 구간 시간이 겹칠 수 있습니다.

계측 APK에서 `F10`은 3D 내부 렌더링 배율 80%와 60%를 전환합니다. 세부 CSV의 `play_80`, `play_60`이 각 배율의 프레임입니다. Perfetto 시스템 트레이스에서 앱 패키지의 ATrace를 활성화하면 세부 구간을 CPU 타임라인에서 확인할 수 있습니다.

## 물리 비교 씬

같은 `physics` 타깃을 Windows와 Android에서 빌드합니다. `STAGE7_DEPENDENCIES`는 `JoltPhysics-5.7.0` 디렉터리가 들어 있는 폴더입니다. Windows의 MSVC·Ninja에서 응답 파일의 한글 경로 인코딩 문제가 발생하면 `physics` 소스와 Jolt 의존성을 영문 임시 경로 아래에 둡니다. Windows는 MSVC 개발자 셸에서 CMake Release를 사용하고, Android는 아래 인수로 NDK에서 각 ABI를 빌드합니다.

```powershell
cmake -S .\android\stage7\physics -B $physicsBuild -G Ninja `
    "-DSTAGE7_DEPENDENCIES=$stage7Dependencies" -DCMAKE_BUILD_TYPE=Release `
    "-DCMAKE_TOOLCHAIN_FILE=$ndk\build\cmake\android.toolchain.cmake" `
    "-DANDROID_ABI=$abi" -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static
cmake --build $physicsBuild
adb -s $device push "$physicsBuild\Stage7PhysicsCheck" /data/local/tmp/jellygame_stage7_physics
adb -s $device shell chmod 700 /data/local/tmp/jellygame_stage7_physics
adb -s $device shell /data/local/tmp/jellygame_stage7_physics
```

계단과 경사를 통과하고 한 번의 트리거 진입·이탈과 저울 접촉을 기록하면 실행 파일이 `0`을 반환합니다. 검증 결과와 기준 빌드 정보는 [7단계 검증 기록](../../docs/7단계_검증_기록.md)에 있습니다.
