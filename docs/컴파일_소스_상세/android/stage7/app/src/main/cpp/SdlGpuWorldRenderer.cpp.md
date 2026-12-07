# SdlGpuWorldRenderer.cpp — SDL GPU Vulkan 월드·UI 렌더링

[현재 소스](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp)

## 자원과 지연 초기화

`State::Initialize()`는 SPIR-V를 받는 Vulkan 장치를 만들고 SDL 창을 스왑체인에 연결합니다. 출력 형식의 합성·스프라이트 파이프라인과 흰색 대체 텍스처만 먼저 만들어 타이틀을 표시합니다. `PrepareWorld()`는 한 번만 실행되며 장면 파이프라인, 그림자·하늘 파이프라인, 미니맵 타깃, 원본 지도 콘텐츠, 플레이어 정점 버퍼 및 공용 `PlayerVisualMotion`을 준비합니다. 동적 캐릭터를 포함한 지형·젤리·훗날 소환할 템플릿과 미니맵 아이콘을 이때 읽습니다. [초기화와 해제](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L350) · [월드 준비](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L408)

`UploadBatch`는 전송 버퍼에 정점·인덱스 또는 텍스처 픽셀을 옮기고 복사 명령을 한 묶음으로 제출합니다. 셰이더는 `.spv` 에셋에서 읽습니다. 메시는 파일 경로와 범위·서브메시별 인덱스를, 텍스처는 경로와 sRGB 여부를, 샘플러는 필터·래핑 값을 기준으로 재사용합니다. 이미지 피치를 압축해 RGBA32를 업로드하고 재질의 표기 정보와 셰이더 이름으로 투명도, 깊이 쓰기, 컬링, 노멀과 셰이더 상수를 조립합니다. [전송 배치](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L188) · [메시와 텍스처 캐시](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L658) · [재질 매핑](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L755)

## 프레임 처리 순서

| 단계 | 산출물과 조건 |
| --- | --- |
| 인스턴스 준비 | 공용 게임 상태에서 맵 이동, 플레이어·젤리 자세와 표시 여부를 읽어 프레임 인스턴스를 만듭니다. 미니맵 방향 표시도 이 시점에 갱신합니다. |
| 스왑체인 확보 | 이미지에 접근하는 대기를 선택적으로 측정합니다. 표면을 복원한 뒤에는 기존 형식과 새 형식이 같은지 검증합니다. |
| 그림자와 월드 | 품질별로 내부 해상도의 색·깊이 타깃을 맞추고 경량 그림자 깊이 패스를 먼저 그립니다. 카메라 레이어와 절두체를 통과한 서브메시를 큐별로 정렬하며, 같은 큐에서 불투명은 가까운 순서, 블렌딩은 먼 순서로 그립니다. |
| 미니맵 | 별도 카메라·타깃으로 장면을 그립니다. 저화질에서는 준비된 타깃을 1/20초 간격으로 갱신하며 캡처, 초기화 또는 품질 변경 시 새로 그립니다. |
| 합성과 스프라이트 | 주 장면 톤 매핑·블룸·비네팅 및 미니맵을 출력 해상도로 합성합니다. 일반 UI는 안전 뷰포트 안에, 앵커 HUD와 배경은 전체 뷰포트를 기준으로 정렬합니다. |

그림자 타깃 검증값은 256~2048로 제한하며 60% 이하에서 최대 512로 제한합니다. GPU 화면 패스의 CPU 제출·준비 계측은 앱 프로파일러의 별도 구간입니다. [렌더 루프](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L502) · [품질별 타깃](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L1064) · [드로 정렬과 재질](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L1145) · [스프라이트 배치](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L1289)

## 캡처와 수명

캡처 프레임은 실제 출력과 같은 형식의 별도 타깃에 그리고 스왑체인에 복사한 뒤 GPU 펜스로 다운로드가 끝날 때까지 기다립니다. 채널 순서를 RGBA/BGRA로 선택해 PNG를 저장합니다. 일반 화면 복귀는 렌더 장치를 유지한 채 SDL 표면 연결만 토글합니다. `State` 소멸 시 GPU 작업을 대기하고 파이프라인·샘플러·버퍼·텍스처·타깃·표면을 정리한 후 장치를 파괴합니다. [PNG 캡처](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L1334) · [Vulkan 표면 연결](../../../../../../../../android/stage7/app/src/main/cpp/SdlGpuWorldRenderer.cpp#L1382)
