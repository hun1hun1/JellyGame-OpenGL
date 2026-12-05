# Android 10단계 개발 앱

현재 앱은 Windows 검증본의 맵과 UI·오디오 에셋을 읽어 SDL GPU Vulkan에서 타이틀부터 결과까지 실행합니다. 왼쪽 스틱으로 이동하고 오른쪽 버튼으로 점프합니다. 설정에서는 이어서 하기, 소리, 다시 하기, 종료를 선택할 수 있습니다. Android 뒤로 가기는 플레이 중 설정을 열고, 설정과 결과 화면에서는 타이틀 복귀 메뉴를 엽니다. [10단계 검증 기록](../../docs/10단계_검증_기록.md)

## 개발 APK 빌드

Android SDK 플랫폼 36, Build Tools 36.0.0, NDK `30.0.16248370`, CMake와 Ninja, JDK 17이 필요합니다. `Build.ps1`은 고정 버전의 SDL3·miniaudio·nlohmann/json·GLM·Jolt·RecastNavigation·Gradle을 내려받아 해시를 검사하고 `build/stage10/JellyGameAndroidStage10-debug.apk`를 생성합니다. `-OutputApk`로 출력 경로를 지정할 수 있습니다. 기본 ABI는 `x86_64,arm64-v8a`이고 `-Abis`로 하나를 선택할 수 있습니다.

저장소 루트의 PowerShell에서 실행합니다. `-Content`는 6단계 검증 ZIP을 푼 `content` 경로입니다. 생략하면 `build/stage6-20261203/release-package/content`를 사용합니다.

```powershell
& .\android\stage7\Build.ps1 -JavaHome 'C:\Program Files\Java\jdk-17'
```

한글 경로에서 네이티브 빌드가 실패하는 환경에서는 CMake·Ninja 실행 파일의 디렉터리와 영문 출력 경로를 지정합니다. 이 저장소의 검증 PC에서는 CMake 4.4.5·Ninja 1.13.2 경로와 영문 출력 경로를 사용했습니다. Java가 공식 Maven 저장소의 TLS 연결에 실패하는 환경에서는 Windows 인증서 저장소를 이 빌드 프로세스에만 적용하는 `-UseWindowsTrustStore`를 사용할 수 있습니다.

```powershell
& .\android\stage7\Build.ps1 -JavaHome $javaHome -CMakeVersion '4.4.5' `
    -CMakeBin $cmakeBin -NinjaBin $ninjaBin -NativeBuildDir 'C:\temp\JellyGame-stage10' `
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

`F6`은 원본 오디오 클립과 믹서를 검사하고, `F9`은 현재 프레임을 `files/stage10-capture.png`에 저장합니다. 검증 앱을 실행하기 전에 앱 전용 `files/mute-test-audio`를 만들면 앱 오디오만 음소거되고 첫 게임의 목표 시드가 Windows 기준 캡처와 맞춰집니다. 이 상태에서 `F7`은 시간 초과, `F8`은 저울 체크포인트를 사용해 결과 화면을 시험합니다.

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
