# AI Agent UI (C++)

Windows에서 실행되는 **C++(Win32) 네이티브 AI Agent 채팅 UI**입니다.  
참조 프로젝트 `AI_Agent_UI`(WPF)의 에이전트 HTTP API(`GET /health`, `POST /chat`) 규격을 그대로 사용합니다.

> 레퍼런스 스타일: [`AI-Fast-Server-Python-`](https://github.com/Jerry97s/AI-Fast-Server-Python-)

---

## 사용 순서

앱을 열면 왼쪽에 현재 채팅, 오른쪽에 Memory Explorer가 표시된다. 기본 서버는 http://127.0.0.1:8787 이다. AGENT_BASE_URL 또는 AI_AGENT_URL로 바꿀 수 있다. 루프백 외에는 HTTPS를 사용한다. 서버가 인증을 요구하면 현재 범위의 토큰을 AGENT_CLIENT_TOKEN에 설정한다.

| 화면 | 동작 |
|---|---|
| New session | 새 thread_id로 시작한다. 승인된 프로젝트 메모리는 유지한다. |
| Memory Explorer · Refresh · < · > | 검토 권한으로 100개씩 조회한다. 목록에서 선택하면 본문이 표시된다. |
| Approve · Reject | 대기 중인 메모리를 승인하거나 거절한다. 승인하면 이후 모델 요청에 포함될 수 있다. |
| Revoke · Quarantine · Restore | 승인 철회, 의심 기록 격리, 거절·철회 기록의 재검토를 요청한다. |
| 입력란 · Send | Enter 또는 Send로 현재 세션에 메시지를 보낸다. |
| Propose note | 같은 입력란의 내용을 메모리로 제안한다. 검사 결과에 따라 대기 또는 격리된다. |

서버가 AGENT_REVIEW_CHAT=1이면 Send 후 왼쪽에 모델 전송 미리보기가 표시된다. 내용을 확인한 후 하단 Approve를 누르거나 Cancel review로 취소한다. 취소하면 입력을 유지한다. 이 설정이 없으면 Send로 바로 모델에 요청한다. 앱에서 서버까지는 원문이 전달되므로 신뢰하는 서버만 지정한다.

저장 결과가 불명확하면 Refresh로 확인한다. 같은 입력을 그대로 재시도하면 창이 유지되는 동안 같은 제안 번호를 사용한다. 네트워크 요청 중 창을 닫으면 진행 중인 호출을 기다리며 이미 전송된 작업이 반영될 수 있다.

## 기술 스택

| 계층 | 기술 |
|---|---|
| UI | Win32 (CreateWindowEx / EDIT / BUTTON / STATIC) |
| HTTP | WinHTTP (`winhttp.dll`) |
| 빌드 | CMake (Visual Studio Open Folder 지원) |
| 인코딩 | UTF-8 ↔ UTF-16 변환(WinAPI) |

---

## 프로젝트 구조

```
AI_Agent_UI_C++/
├── CMakeLists.txt
├── README.md
└── src/
    ├── main.cpp              # Win32 UI + 비동기 요청/응답
    ├── http_agent_client.h
    ├── http_agent_client.cpp # WinHTTP로 /health, /chat 호출
    ├── strings.h
    └── strings.cpp           # UTF-8/UTF-16, 환경변수
```

---

## 빌드 및 실행 (CMake + Visual Studio)

### 사전 조건

- Windows 10/11
- Visual Studio 2022 (C++ Desktop 개발 워크로드 권장)
- (선택) CMake가 PATH에 있으면 CLI 빌드 가능

### Visual Studio

Visual Studio에서 폴더 열기(Open Folder)로 `AI_Agent_UI_C++`를 열고 빌드/실행합니다.

### CLI (CMake 설치된 경우)

```powershell
cmake -S . -B build -G "Visual Studio 17 2022"
cmake --build build --config Release
.\build\Release\AiAgentUiCpp.exe
```

---

## 서버와 테스트

[Python 서버 설정](https://github.com/Jerry97s/AI-Fast-Server-Python-)에서 API 서버를 시작한다.
메모리와 검토 모드는 해당 기능이 있는 서버가 필요하다. 기존 /chat 응답의 reply만 있는 경우에도 대화할 수 있다.
Windows.Data.Json으로 요청과 응답을 처리한다. 빌드 후 아래 명령으로 JSON과 세션 처리 테스트를 실행한다.

```powershell
ctest --test-dir build -C Release --output-on-failure
```
