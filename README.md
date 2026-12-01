# JellyGame-OpenGL

Unity로 제작한 JellyGame을 Windows x64 C++17 및 OpenGL 3.3 Core로 이식하는 프로젝트입니다.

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
| `O` | 판정 색과 레벨에 목표값을 넣습니다. 저울이 눌린 뒤 조건을 판정합니다. |
| `Enter`, `F5`, `Esc` | 결과에서 재시작, 즉시 재시작, 창 닫기에 사용합니다. |

저울을 직접 시험하려면 `& $exe --stage2-play $data --checkpoint scale`로 실행한 뒤 저울 위에서 `O`를 누릅니다. `--trace <CSV 경로>`로 이벤트를 기록할 수 있습니다.

## 1단계 테스트 씬 실행

저장소 루트에서 다음 명령을 실행합니다. 현재 작업 폴더에는 Unity에서 내보낸 데이터와 Windows x64 Release 실행 파일이 있습니다.

```powershell
& '.\build\vs2022-x64\Release\JellyGameOpenGL.exe' --stage1-sample '.\build\unity-export\Stage 1 데이터'
```

테스트 씬에서 `P`는 게임 시계를 일시정지하거나 재개하고, `Esc`는 창을 닫습니다. 추출·빌드·검증 명령은 [Unity 에셋 내보내기](tools/unity-export/README.md)에 있습니다.
