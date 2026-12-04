# PulseNS1 — 제로 레이턴시 · 고함 보존 보이스 디노이저 (RNNoise 기반 VST3)

RNNoise의 신경망을 **분석에만** 쓰고, 실제 소리는 지연 없는 최소위상 필터로 처리하는 VST3 플러그인입니다.

| 목표 | 결과 (합성 테스트 장면, 아래 "테스트 결과" 참고) |
|---|---|
| 모니터링 지연 없음 | **0 ms** (Low 모드 5 ms). 기존 RNNoise는 20 ms |
| 고함 · 고음이 잘리지 않음 | 클리핑된 비명 **0 dB**, 고음 노래 **0 dB** 유지. 기존 RNNoise는 각각 -58 dB, -127 dB로 지워짐 |
| 박수 · 책상 소리는 통과 | 박수 -0.3 dB (기존 RNNoise -21.5 dB) |
| 키보드 · 마우스는 "줄이기만" | 약 -5~-6 dB (기본 Click Reduction 8 dB) |
| 호흡은 살리되 큰 숨은 제한 | 보통 호흡 -1.3 dB 유지, 큰 숨은 말소리보다 약 -11.5 dB 아래로 제한 |
| 지속 잡음 제거 | 최대 Noise Reduction 값만큼 (기본 30 dB) |
| 험 | 범위에서 제외 (외부 디험이나 노치 필터를 앞단에 두세요) |

---

## 1. 구조

```
in ─┬─[look-ahead 0 / 5 ms]─┬─[최소위상 FIR ← 32밴드 게인]─┐
    │                       └──────────── dry ───────────────┤ 트랜지언트 통과량(o)
    │                                                        ├─ × 클릭 게인 × 호흡 게인 ─▶ out
    └─ mono ─▶ 48 kHz 리샘플 ─▶ RNNoise 분석(합성 안 함)      │
                                 ├ 밴드별 게인 (신경망)        │
                                 ├ 밴드별 SNR 가드 (큰 소리 = 신호)
                                 ├ 보이싱(피치 상관) → 음성 보호 / 호흡 판별
       빠른 엔벨로프 ─▶ 트랜지언트 판별 (클릭 vs 박수·큰 소리) ─┘
```

- **RNNoise는 오디오를 버퍼링하지 않습니다.** 10 ms마다 32개 밴드 게인만 계산하고(`rnnoise_analyze_frame`, PulseNS1에서 추가한 함수), 그 게인으로 **최소위상 FIR**(약 10.7 ms 길이)을 다시 설계한 뒤 5 ms 동안 크로스페이드합니다. 오디오 경로에 버퍼링 지연이 없습니다.
- **SNR 가드:** 밴드마다 정상 잡음 바닥을 추적합니다. 바닥보다 14~26 dB 이상 큰 소리는 신경망 판단과 관계없이 통과시킵니다. 고함, 비명, 고음, 박수가 이 덕분에 살아남습니다.
- **트랜지언트 판별:** 샘플 단위로 급격한 상승(+9 dB)을 감지하면 즉시 통과(o→1)시키고, 3 ms 동안 피크를 봅니다. 피크가 `Click Threshold`보다 작으면 **클릭**으로 보고 `Click Reduction`만큼 줄이고, 크면 박수나 큰 소리로 보고 그대로 통과시킵니다. 말하는 중에는 클릭 감쇠를 절반만 적용해서 자음이 상하지 않게 합니다.
- **호흡:** 무성음이고, 잡음 형태이고, 중심 주파수가 5 kHz 미만이고, 말이 끝난 뒤 1.5 s 이내인 소리를 호흡으로 봅니다. 30 ms 뒤에는 **살리고**(신경망은 호흡을 잡음으로 지우려 하기 때문), 50 ms 뒤부터는 말소리 평균보다 `Breath Level` dB 아래로 **제한**합니다.
- **톤 유지(먹먹함 방지):** RNNoise와 SNR 가드는 목소리에서 에너지가 작은 고음역(치찰음, 공기감)을 몸통 대역보다 더 많이 깎습니다. 그러면 말하는 동안 고음이 비스듬히 줄어 먹먹하게 들립니다. 그래서 3.4 kHz 이상 대역은 목소리 몸통(300 Hz~3.4 kHz)이 열린 만큼 같이 열고, 몸통보다 최대 1.5 dB(8 kHz 이상 기준)까지만 더 깎이게 제한합니다. 쉬는 구간에서는 몸통도 닫혀 있으니 잡음 제거량은 그대로입니다. 대신 말하는 동안 고음역에 남는 잡음이 조금 늘어나며, 대부분 목소리에 가려집니다. 내부 값은 `vk::Params::airTiltDb`입니다.
- **Low 모드(5 ms):** 오디오만 5 ms 늦춥니다. 클릭 판별(3 ms)이 클릭의 첫 부분을 포함할 수 있게 됩니다. 호스트에는 240 samples @ 48 kHz로 보고합니다.

## 2. 파라미터 (UI 제작용)

`plugin/Source/PluginProcessor.h`의 `ParamID` 참고. 모두 `AudioProcessorValueTreeState`에 등록되어 있습니다.

| ID | 이름 | 범위 | 기본값 | 설명 |
|---|---|---|---|---|
| `reduction` | Noise Reduction | 0~60 dB | 30 | 지속 잡음 최대 감쇠량 |
| `clickReduction` | Click Reduction | 0~24 dB | 8 | 키보드·마우스 클릭 감쇠량 |
| `clickThreshold` | Click Threshold | -60~0 dBFS | -30 | 이보다 작은 순간음은 클릭, 크면 박수로 보고 통과 |
| `breathControl` | Breath Control | on/off | on | 큰 호흡 제한 켜기 |
| `breathLevel` | Breath Level | 0~30 dB | 12 | 호흡을 말소리보다 최소 몇 dB 아래로 둘지 |
| `mix` | Mix | 0~100 % | 100 | Dry/Wet |
| `latencyMode` | Latency Mode | Zero (0 ms) / Low (5 ms) | Zero | |

### 미터 (UI 표시용)

`PulseNS1Processor::meters()` → `vk::Meters` (`core/vk_denoiser.h`). 오디오 스레드가 쓰고 UI 타이머에서 읽으면 됩니다. 모두 `std::atomic<float>`입니다.

| 필드 | 값 |
|---|---|
| `bandGain[32]` | 밴드별 현재 게인 0~1 (100 Hz ~ 17.8 kHz). 스펙트럼 감쇠 표시용 |
| `noiseReductionDb` | 평균 감쇠량 (양수 dB) |
| `clickGainDb`, `breathGainDb` | 현재 클릭·호흡 감쇠 (0 이하 dB) |
| `transientOpen` | 0~1, 순간음이 통과 중인 정도 |
| `vad`, `voicing` | 음성 확률, 피치 상관 |
| `inputDb`, `outputDb` | 블록 피크 레벨 |

### UI (4종 테마)

창 오른쪽 위 **A | B | C | D** 버튼으로 바로 바꿉니다. 고른 테마와 창 크기(70~150 %)는 프로젝트(세션)에 함께 저장됩니다.

| 테마 | 모양 | 조작 |
|---|---|---|
| A 빈티지 콘솔 | 노브, 앰버 숫자창, 램프 키 | 노브 위아래 드래그 |
| B 다크 글래스 | 카드 + 페이더 | 페이더 클릭(그 위치로 이동)·좌우 드래그 |
| C 크림 스튜디오 | 얇은 페이더 + 주황 사각 손잡이 | 페이더 클릭·좌우 드래그 |
| D 네온 홀로 | 링 다이얼(빛 호가 값만큼 차오름) + 페이더 | 다이얼 위/오른쪽 드래그 = 증가 |

모든 테마 공통:
- **숫자(dB / %)를 클릭하면 직접 입력**할 수 있습니다. `18`, `+18`, `18 dB`, `-30dBFS`, `75%`, `12,5` 형태를 받으며, Enter는 적용, Esc는 취소입니다. 범위를 넘으면 최대/최소로 맞춥니다. Breath Level은 `12`와 `-12`를 같은 값(말소리보다 12 dB 아래)으로 받습니다.
- 마우스 휠로 조절하고, 더블클릭하면 기본값으로 돌아갑니다.
- BYPASS는 호스트의 바이패스와 연결되어 있고, 지연 시간은 유지됩니다.

소스: `plugin/Source/ConsoleUI.*`(공통 컨트롤), `Theme*.cpp`(테마별 배치·그리기), `PluginEditor.*`.

## 3. 빌드

필요: CMake 3.22 이상, C++17 컴파일러(VS 2022 / Xcode / GCC·Clang), 인터넷(JUCE와 RNNoise 모델 다운로드).

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
# 결과: build/plugin/PulseNS1_artefacts/Release/VST3/PulseNS1.vst3
```

- **Windows:** "x64 Native Tools for VS 2022"에서 위 명령을 실행합니다. 결과 `PulseNS1.vst3` 폴더를 `C:\Program Files\Common Files\VST3\`에 복사하면 됩니다.
- **GitHub Actions:** 저장소에 올리면 `.github/workflows/build.yml`이 Windows, macOS(VST3+AU, Universal), Linux 빌드와 테스트를 돌리고 아티팩트로 올려 줍니다.
- RNNoise 모델(58 MB)은 configure 때 `media.xiph.org`에서 받아 SHA-256으로 검증합니다. 오프라인이면 `-DPULSENS1_RNNOISE_MODEL_TARBALL=/path/rnnoise_data-<hash>.tar.gz`로 지정하세요.
- 로컬 JUCE 사용: `-DJUCE_DIR=/path/to/JUCE`
- 테스트 도구만 빌드: `-DPULSENS1_BUILD_PLUGIN=OFF`

## 4. 테스트

```bash
# 오프라인 처리 (WAV → WAV). 기존 RNNoise와 비교하는 모드 포함
build/vk_offline --mode pulsens1|rnnoise|rnnoise-vad [--low-latency] [--trace t.csv] in.wav out.wav

# 합성 테스트 장면 생성 + 비교표 (python: numpy scipy soundfile, parquet면 pyarrow)
python3 tests/make_scene.py <speech.parquet | 음성 WAV 폴더> scene/
python3 tests/evaluate.py build/vk_offline scene/

# VST3를 JUCE 호스트로 로드해서 검사 (-DPULSENS1_BUILD_HOST_TEST=ON)
build/plugin/vk_host_test_artefacts/Release/vk_host_test build/plugin/PulseNS1_artefacts/Release/VST3/PulseNS1.vst3

# UI 검사: 4개 테마 화면 PNG 저장, 숫자 직접 입력, 페이더/다이얼 드래그, 테마 저장
build/plugin/vk_ui_test_artefacts/Release/vk_ui_test demo_audio/1_input_original.wav ui_shots 6
```

### 테스트 결과 (Linux, 48 kHz)

장면 구성: LibriSpeech 실제 음성, 팬 잡음 -52 dBFS, 합성한 고함·비명·고음·박수·클릭·호흡. 값은 구간별 **출력 레벨 − 입력 레벨(dB)**이며, 0에 가까울수록 보존된 것입니다.

```
                                    PulseNS1 0ms    PulseNS1 5ms        RNNoise  RNNoise+VAD60
latency (ms)                                0.0            5.0           20.0           20.0
noise-only section (dB)                   -28.2          -28.3          -56.5         -196.8
normal speech (dB)                         -0.1           -0.1           -0.2           -0.2
shout (dB)                                 -0.1           -0.1           -0.6           -0.6
scream, clipped (dB)                       -0.0           -0.0          -58.5         -239.6
sung high note (dB)                        -0.0           -0.0         -127.1         -226.6
clap (dB)                                  -0.3           -0.0          -21.5         -141.0
keyboard click (dB)                        -5.4           -6.1          -95.8         -182.5
far/quiet click (dB)                      -29.9          -29.9          -96.3         -180.9
click under speech (dB)                    -0.8           -0.6          -18.0          -32.0
very soft breath (dB)                     -30.0          -30.0          -98.5         -194.3
normal breath (dB)                         -1.3           -1.3          -97.4         -203.1
loud breath (dB)                           -7.5           -7.7          -89.7         -213.4
loud breath vs speech, output (dB)        -11.3          -11.5          -93.5         -173.8
```

추가 검사 (모두 통과):
- 블록 크기 1~8192에서 출력이 비트 단위로 동일
- 스테레오 채널 링크
- 32/44.1/88.2/96 kHz 동작
- 디지털 무음, 풀스케일 잡음, DC 입력에서 NaN/Inf 없음
- 팬 잡음이 갑자기 15 dB 커져도 0.5 s 안에 다시 억제됨
- VST3 호스트 테스트: 파라미터, 상태 저장·복원, 레이턴시 보고, 에디터

CPU: 48 kHz 모노 기준 실시간의 약 30배, 즉 코어 하나의 약 3%입니다 (RNNoise AVX2 경로 사용).

## 5. DAW 호환성

| 항목 | 처리 |
|---|---|
| 채널 | 모노, 스테레오, 서라운드(2.1~7.1, 입출력 같은 배치), **모노→스테레오**(모노 마이크를 스테레오 트랙에 걸 때). StudioPulse/OBS를 5.1로 설정해도 로드됨 |
| 지연 보고 | Zero 0 samples, Low 240 samples @48 kHz. 모드를 바꾸면 호스트에 바로 알리고, 전환 순간은 3 ms 페이드로 틱 소리 없이 넘어감 |
| 재활성화 | 호스트가 처리 도중 다른 스레드에서 재활성화해도(StudioPulse/OBS의 지연 변경 처리) 버퍼를 건드리지 않음 |
| 창 수명 | 폰트·텍스처는 마지막 창이 닫힐 때 해제하고, 큐에 남겨 두는 지연 삭제가 없음(프로젝트를 닫거나 DAW를 종료할 때 안전) |
| 바이패스 | 호스트 바이패스 버튼과 연결. 호스트가 자체 바이패스를 써도 같은 지연 경로를 거치므로 Low 모드에서 타이밍이 튀지 않음 |
| 창 크기 | 가로세로 비율을 강제하지 않음(일부 DAW에서 크기 조정이 반복되며 멈추는 문제 방지). 화면은 비율을 유지한 채 가운데 정렬 |
| UI 부하 | 미터는 값이 바뀔 때만 다시 그림. 200% 배율에서도 한 번 그리는 데 5 ms 이하(테스트 기준) |
| 세션 저장 | 테마·창 크기는 UI가 아닌 저장 시점에 기록하므로, 다른 스레드에서 저장하는 DAW와 충돌하지 않음 |
| 비정상 입력 | 앞 플러그인이 NaN이나 Inf를 보내도 해당 샘플을 무음으로 바꿔 상태가 망가지지 않음 |
| Windows | C++ 런타임을 정적으로 링크하므로 VC++ 재배포 패키지가 없어도 로드됨 |
| macOS | VST3와 AU(Logic, GarageBand). ad-hoc 서명. CI에서 Apple `auval` 실행 |
| REAPER | 7.86(Linux)에서 렌더로 확인. 지연 보정 오차 0 샘플, 자동화로 모드를 바꿔도 정렬 유지, 바이패스 널 −157 dBFS |
| StudioPulse | `vk_obs_host_test`가 StudioPulse(obs-vst3)와 같은 순서로 VST3를 불러 검사. StudioPulse는 플러그인 지연을 반영하지 않으므로 **Zero 모드 권장** |

자동 테스트(`vk_host_test`)는 실제 DAW처럼 VST3를 불러온 뒤 다음을 검사합니다.
- 오디오 스레드를 돌리는 중에 창을 열고, 크기를 바꾸고, 닫기 반복
- 지연 모드를 매 블록마다 전환하며 다시 준비(prepare)
- NaN 입력과 길이 0 블록
- 모노→스테레오
- 22.05/44.1/48/88.2/96/192 kHz, 블록 크기 1~8192
- 지연 모드 전환 순간의 틱 소리

Pro Tools(AAX)는 Avid SDK와 서명이 필요해서 지원하지 않습니다.

알려진 버그와 수정 내역은 [docs/BUG_REPORT.md](docs/BUG_REPORT.md)에 정리되어 있습니다.

## 6. 알려진 한계

- **테스트는 합성 장면입니다.** 실제 고함이나 실제 키보드 녹음으로 다시 튜닝해야 합니다. 내부 상수는 `core/vk_denoiser.cpp` 맨 위에 모여 있습니다.
- **Zero 모드에서 클릭은 "일부만" 줄어듭니다.** 클릭의 첫 3 ms(판별 시간)는 그대로 지나갑니다. 더 줄이려면 Low 모드를 쓰세요.
- **잡음 바닥에 묻힐 만큼 작은 클릭이나 호흡은** 순간음이나 호흡으로 판별되지 않고 잡음으로 처리되어 `Noise Reduction`만큼 줄어듭니다.
- **큰 숨은 시작 후 약 50 ms부터 제한됩니다.** 지연 없이 처리하므로 미리 알 수 없습니다.
- **v0.1의 먹먹함 문제는 수정했습니다.** 당시 테스트 음성(LibriSpeech)은 16 kHz 녹음이라 8 kHz 이상 고음역이 없어서 이 문제를 잡지 못했습니다. 지금은 44.1 kHz 녹음(Hi-Fi TTS)으로 대역별 감쇠량을 측정합니다. 잡음 −42 dBFS 조건에서 말하는 동안 14~18 kHz 감쇠가 −6~−12 dB에서 약 −2~−4 dB로 줄었습니다. 비교 음원은 `demo_audio/clarity/`에 있습니다.
- 최소위상 필터라서 위상이 약간 바뀝니다. 그래서 `Mix`를 100% 미만으로 두면 약한 콤 필터 효과가 생길 수 있습니다.

## 7. 라이선스

- RNNoise: BSD-3-Clause (`third_party/rnnoise/COPYING`). PulseNS1는 `rnnoise_analyze_frame()`만 추가했습니다.
- JUCE 8: **AGPLv3 또는 상용 라이선스.** 소스를 공개하지 않고 배포·판매하려면 JUCE 상용 라이선스가 필요합니다.
- `demo_audio/clarity/` 음성: Hi-Fi TTS (Bakhturina et al., 2021), CC BY 4.0
- 글꼴(SIL OFL 1.1): Barlow Condensed, IBM Plex Mono / Sans KR(한글 2,350자 서브셋), Inter(라틴 서브셋). `plugin/Resources/fonts/OFL-*.txt`
- PulseNS1 자체 코드의 라이선스는 아직 정하지 않았습니다.
