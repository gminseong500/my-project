# Grand 88 — VST3 피아노 플러그인 소스

브라우저용 Grand 88과 같은 합성 엔진을 쓰는 JUCE 기반 VST3 악기입니다.
샘플 파일 없이, 플러그인을 처음 불러올 때 88건반 × 벨로시티 3단계 음색을 직접 계산합니다.
8코어 PC 기준 몇 초 걸리고, 준비 중에도 바로 연주할 수 있습니다.

## 폴더 구성

| 파일 | 역할 |
|---|---|
| `Source/PianoEngine.h` | 합성 엔진 (비조화 배음, 2현 맥놀이, 해머 소리, 2단 감쇠, 64보이스, 서스테인, 댐퍼) |
| `Source/PluginProcessor.*` | 파라미터 7개, 프리셋 5개, 톤 필터, 리버브, 리미터, MIDI 처리, 상태 저장 |
| `Source/PluginEditor.*` | 노브, 프리셋 메뉴, 서스테인 버튼, 88건반 화면, 레벨 미터 |
| `CMakeLists.txt` | 빌드 설정 (VST3 + 단독 실행 exe) |
| `.github/workflows/build-windows.yml` | GitHub에서 자동 빌드 |

## 방법 A: 내 PC에서 빌드

1. 설치 (모두 무료)
   - **Visual Studio 2022 Community** — 설치 화면에서 "C++를 사용한 데스크톱 개발" 체크
   - **CMake** 3.22 이상 — 설치 시 "Add CMake to PATH" 선택
   - **Git** — CMake가 JUCE를 자동으로 내려받을 때 사용
2. 이 폴더에서 명령 프롬프트를 열고 실행

   ```
   cmake -B build -A x64
   cmake --build build --config Release
   ```

   처음에는 JUCE를 내려받느라 몇 분 걸립니다. 인터넷이 없으면 JUCE를 직접 받아 이 폴더 안에 `JUCE` 이름으로 넣으면 됩니다.
3. 결과물
   - `build\Grand88_artefacts\Release\VST3\Grand88.vst3` — 플러그인 (내부의 `Contents\x86_64-win\Grand88.vst3`가 실제 DLL)
   - `build\Grand88_artefacts\Release\Standalone\Grand88.exe` — DAW 없이 바로 실행해 보는 버전

## 방법 B: Visual Studio 없이 GitHub에서 빌드

1. GitHub에 새 저장소를 만들고 이 폴더 전체를 올립니다 (`.github` 폴더 포함).
2. 저장소의 **Actions** 탭에서 "Build Windows VST3"가 자동 실행됩니다 (약 10분).
3. 끝나면 실행 기록 아래 **Artifacts**에서 `Grand88-VST3-Windows`를 내려받습니다.

## 설치

`Grand88.vst3` 폴더 통째로 아래 위치에 복사한 뒤 DAW에서 플러그인을 다시 검색합니다.

```
C:\Program Files\Common Files\VST3\
```

FL Studio, Cubase, Ableton Live, Reaper, Studio One 등 VST3를 지원하는 DAW에서 쓸 수 있습니다.

## 조작

- 노브: 드래그로 조절, 더블클릭하면 기본값
- 화면 건반: 건반 아래쪽을 누를수록 세게 칩니다
- 컴퓨터 키보드: 건반 영역을 클릭한 뒤 A W S E D F T G Y H U J K (A = 가운데 도)
- 서스테인: MIDI CC64 페달 또는 화면의 Sustain 버튼
- 모든 파라미터는 DAW 자동화가 되고, 프로젝트에 저장됩니다

| 파라미터 | 범위 | 기본값 |
|---|---|---|
| Volume | 0–100% | 80% |
| Tone | −12 ~ +6 dB | 0 |
| Reverb | 0–100% | 28% |
| Stereo Width | 0–100% | 60% |
| Release | 0.05–1.5 s | 0.25 s |
| Touch (벨로시티 커브) | 0.4–2.2 | 1.0 |
| Tuning A4 | 430–450 Hz | 440 |

## 참고

- 메모리는 약 140MB(48kHz 기준)를 씁니다. 음색을 미리 계산해 두는 방식이라 연주 중 CPU 부담은 작습니다.
- VST2 `.dll` 형식은 Steinberg가 SDK 배포를 중단해 넣지 않았습니다.
- JUCE는 개인·소규모 사용은 무료지만, 플러그인을 판매하거나 배포하려면 JUCE 라이선스 조건을 확인하세요.
- 원본 4Front Piano의 샘플·그래픽은 사용하지 않았습니다.
