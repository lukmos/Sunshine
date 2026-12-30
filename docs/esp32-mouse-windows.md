# Windows에서 ESP32-S3 마우스 출력 사용 및 패치 재적용

이 패치는 Moonlight 마우스 이벤트를 Sunshine에서 받은 뒤, Windows 기본 마우스
출력 대신 ESP32-S3의 USB CDC로 보냅니다. ESP32-S3가 Windows에 표준 HID 마우스
보고서를 전송합니다. 별도 Windows 보조 앱이나 펌웨어 변경은 필요 없습니다.

패치는 `lukmos/Sunshine`의 `76054f62452bf0a3b9f8c5ac1313248443637ad8`을
기준으로 작성했습니다. 다른 Sunshine 버전에서는 재적용과 Windows 런타임 검증이
필요합니다. 이 문서의 대상은 본인이 관리하는 Windows 데스크톱이나 테스트 앱에서의
수동 터치 입력입니다.

## 설정과 동작

1. 기존 ESP32-S3 브리지 펌웨어 v1을 사용합니다. 네이티브 USB에 연결한 뒤,
   Windows 장치 관리자에서 `VID_303A&PID_4005`의 CDC 포트를 확인합니다.
2. 기존 보조 앱과 진단 스크립트가 포트를 점유 중이면 종료합니다.
3. Sunshine을 종료하고, 사용하는 `sunshine.conf`를 백업한 뒤 아래 두 항목을
   설정합니다. 기본 설치 경로는 `%ProgramFiles%\Sunshine\config\sunshine.conf`입니다.
   `auto`는 USB VID/PID와 펌웨어 제품명이 일치하는 CDC 포트를 찾습니다.
   보드가 여러 대거나 Windows에서 제품명을 확인하지 못하면 `COM5`처럼 포트를 직접
   지정할 수 있습니다. 위 두 추가 옵션은 설정 파일 전용입니다.

   ```ini
   mouse = enabled
   esp32_mouse_port = auto
   dd_config_keep_on_session_end = enabled
   ```

4. 패치한 Sunshine을 시작하고 Moonlight를 새로 연결합니다. Sunshine 로그에
   `ESP32 mouse output selected on auto`가 표시됩니다. 연결이 시작되면
   `ESP32 mouse: opened COM5`처럼 실제 포트가 표시됩니다. 이 줄은 포트 열기 성공이며,
   로그 수준이 Debug이면 첫 이동 또는 버튼을 COM에 썼을 때 `first report written`도
   표시됩니다. USB HID 출력 여부는 Windows Raw Input으로 별도 확인합니다.
5. `dd_config_keep_on_session_end = enabled`이면 세션 연결 해제, Moonlight의 종료 요청,
   스트리밍 앱 종료에 따른 자동 디스플레이 복원을 건너뜁니다. 기본값은
   `disabled`입니다. Sunshine 프로세스 종료 또는 재시작 시의 복구 동작은 유지합니다.
   디스플레이를 스트리밍 중에도 바꾸지 않으려면 `dd_configuration_option = disabled`를 사용하세요.

`esp32_mouse_port`를 비워 두거나 제거하면 기존 Sunshine 입력 경로를 사용합니다.
옵션이 설정된 상태에서 COM 포트 열기 또는 전송에 실패하면 Sunshine은 오류를
기록하고 마우스 이벤트를 버립니다. 동일 이벤트를 기존 Windows 경로로 다시 보내지
않습니다. 복구하려면 보드 연결을 확인하거나 옵션을 제거하고 Sunshine을 재시작합니다.

현재 펌웨어의 절대 HID 좌표는 Windows 주 모니터에 매핑됩니다. Moonlight로
**주 모니터를 스트리밍**하고 직접 터치 모드를 사용하세요.
`outside the primary display`가 로그에 나오면 스트리밍 대상이 주 모니터인지 확인하세요. 가상 모니터를
스트리밍한다면 Windows에서 그 화면을 주 모니터로 지정하거나 Sunshine에서
`dd_configuration_option = ensure_primary`를 사용한 뒤 검증하세요. 가상
데스크톱 내 주 모니터의 원점을 반영하며, 주 모니터 바깥의 절대좌표는 보내지
않습니다. 터치·펜 Digitizer 기능은 이 모드에서 광고하거나 Windows로 전달하지
않습니다. Moonlight가 터치를 마우스 좌표와 버튼으로 보내는 설정을 사용하세요.
키보드와 게임패드는 기존 경로를 사용합니다. 이 패치는 모든 종류의 입력을
ESP32로 이관하는 기능을 제공하지 않습니다.

펌웨어와 통신할 때 왼쪽·오른쪽·가운데·보조 버튼은 HID 상태 비트로,
스크롤은 완전한 휠 단위로 전송합니다. 버튼이 눌린 동안 세션을 유지하고,
입력 해제와 스트림 종료 시 버튼 상태를 정리합니다. 보드가 물리적으로
분리된 경우 USB 전송은 중단되며 펌웨어의 시간 제한도 적용됩니다.

## 소스 업데이트 후 적용

기존 패치와 테스트 로그를 저장소 외부에도 보관하세요. 공식 설치 프로그램을
실행하면 패치한 바이너리가 교체될 수 있으므로, 업데이트할 때 새 소스를
빌드해 패치 바이너리를 다시 배포해야 합니다.

1. 현재 사용 중인 버전의 설정과 패치 바이너리를 백업합니다.
2. 새 작업 분기에서 대상 릴리스 태그 또는 커밋을 체크아웃하고, 해당 버전의
   하위 모듈을 받습니다. 아래 명령은 깨끗한 저장소에서 실행합니다.

   ```bash
   git fetch --tags origin
   git switch -c esp32-mouse-next <업데이트할-태그-또는-커밋>
   git submodule update --init --recursive
   git apply --check /path/to/sunshine-esp32-mouse.patch
   git apply --index /path/to/sunshine-esp32-mouse.patch
   git diff --cached --check
   ```

3. 적용 확인이 실패하면 강제로 덮어쓰지 마세요. 변경점을 검토한 뒤, 깨끗한
   분기에서 `git apply --3way --index /path/to/sunshine-esp32-mouse.patch`로
   적용을 시도하고 충돌을 직접 해결합니다. 특히 아래 지점을 새 버전의
   구조에 맞춰 확인합니다.

   | 지점 | 업데이트 후 확인할 조건 |
   | --- | --- |
   | `src/config.h`, `src/config.cpp` | 옵션 기본값은 비어 있고 Windows에서 설정 파일을 읽습니다. |
   | `src/platform/virtualhid_input.cpp` | 절대·상대 이동, 버튼, 휠은 ESP32 출력 이후 기존 백엔드로 진행하지 않습니다. |
   | `src/platform/windows/input.cpp` | 전용 모드에서 Native Pen/Touch를 광고하지 않고 종료 시 포트를 닫습니다. |
   | `src/stream.cpp`, `src/process.cpp`, `src/nvhttp.cpp` | 정상 종료 시 디스플레이 유지 설정을 따릅니다. |
   | `src/input.cpp` | 연결 종료 시 기존 버튼 해제 후 ESP32 세션을 정리합니다. 다른 연결이 소유한 버튼을 임의로 해제하지 않습니다. |
   | `cmake/compile_definitions/windows.cmake` | Windows 타깃에 ESP32 CDC 구현이 포함됩니다. |

4. Windows MSYS2 UCRT64에서 해당 릴리스의 [Windows CI 의존성 목록](../.github/workflows/ci-windows.yml)을
   설치하고, 빌드합니다. PowerShell에서 저장소 디렉터리로 이동한 뒤 실행하는 예입니다.

   ```powershell
   C:\msys64\msys2_shell.cmd -defterm -here -no-start -ucrt64 -c "cmake -S . -B cmake-build-esp32 -G Ninja -DBUILD_WERROR=ON -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSUNSHINE_ASSETS_DIR=assets && cmake --build cmake-build-esp32"
   C:\msys64\msys2_shell.cmd -defterm -here -no-start -ucrt64 -c "./cmake-build-esp32/tests/test_sunshine.exe --gtest_filter=Esp32MouseProtocol.*"
   ```

5. 해당 릴리스의 방식대로 실행 파일과 필요한 런타임 및 assets를 함께 배포합니다.
   기존 Sunshine 서비스와 테스트 인스턴스를 동시에 실행하면 포트가 충돌할 수
   있으므로 하나만 실행하세요. 테스트를 통과한 패치를 커밋하고, 다음 업데이트에서
   사용할 패치를 `git format-patch -1 --stdout`으로 다시 내보낼 수 있습니다.

## Windows 실기 합격 기준

- 기존 보조 앱을 종료하고 Raw Input 진단 창을 주 모니터에서 최대화합니다.
  Moonlight를 새로 연결한 뒤 F2를 누르고, 테스트 창 가운데 및 모서리를 세 번
  탭하고 한 번 드래그합니다.
- 버튼 누름과 해제가 정확히 네 쌍이어야 합니다. 버튼에 해당하는 `raw` 줄의
  장치 핸들이 모두 ESP32의 `VID_303A&PID_4005`와 연결돼야 합니다. 터치 위치에서
  이동이 맞고, 드래그 중에 버튼이 풀리지 않아야 합니다. 같은 동작의 버튼이
  원래 장치나 주입 입력으로 함께 기록되면 실패입니다.
- 드래그 도중 Moonlight 연결을 끊었을 때 버튼이 풀리는지 확인합니다. COM
  연결이 없을 때는 마우스 이벤트가 기본 경로를 통해 들어오지 않아야 합니다.
- `dd_config_keep_on_session_end = enabled`로 스트림을 시작하고 종료합니다.
  종료 전후의 모니터 구성과 해상도가 같은지 확인합니다.
- Windows 재부팅 후 COM 번호가 바뀌었으면 `esp32_mouse_port = auto` 상태에서
  `ESP32 mouse: opened COM…`이 새 번호를 표시하는지 확인합니다.
- `esp32_mouse_port`를 제거한 뒤 재시작해 기존 마우스 경로가 복구되는지도
  확인합니다. 그 후 필요하면 원래의 공식 Sunshine 패키지로 롤백합니다.
