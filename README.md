# AdvancedMerge

Windows용 코드 비교 및 병합 프로그램입니다. C++20, Win32 API, Direct2D로 만들었습니다.

## 기능

- 파일 비교. 비슷한 줄끼리 맞추고, 줄 안에서 달라진 단어를 강조하고, 옮겨진 줄을 따로 표시
- 좌우에서 바로 고치기, 찾기와 바꾸기(정규식 포함), 되돌리기. 편집 잠금을 켜면 키보드로 글자가 바뀌지 않음
- 차이, 고른 줄, 전체를 좌우로 복사. 가운데 화살표를 Ctrl과 함께 누르면 지우지 않고 뒤에 덧붙임
- 두 줄을 직접 맞추기, 공백·대소문자·주석 무시, 정규식 무시, 이름이 바뀐 변수를 같은 것으로 보기
- 폴더 비교. 이름으로 거르기, 폴더 사이 복사와 휴지통으로 삭제, HTML 보고서
- 3-way 병합. 충돌마다 왼쪽, 오른쪽, 둘 다, 직접 고치기 가운데 선택
- 저장소 화면. 커밋을 누르면 바뀐 코드가 바로 보임. 커밋, 가져오기, 받기, 올리기, 브랜치, 병합, 치워 두기, 태그, 커밋 하나만 가져오기와 되돌리기. 원본은 공유폴더와 GitHub 같은 서버를 모두 쓸 수 있음. Git 저장소가 아닌 폴더도 열면 저장소로 만듦. Git for Windows가 있어야 함
- 탭, 비교 스타일 두 가지, 테마 25종(Windows 95, XP, Vista, 7 포함), 차이 색상 변경과 내보내기, 코드 축소 보기
- 저장할 때 인코딩과 줄바꿈을 유지하고 이전 파일을 백업. 비정상 종료 뒤에는 저장하지 않은 편집을 되살림
- 탐색기 우클릭의 Compare Select와 Compare with '파일명'

## 빌드

Visual Studio 2022에서 `AdvancedMerge.sln`을 열고 Release, x64로 빌드합니다. 결과는 `bin\Release`에 생깁니다.

리눅스에서는 MinGW-w64로 만듭니다.

```
cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake-mingw.toolchain -DCMAKE_BUILD_TYPE=Release
cmake --build build
installer/build.sh 1.0.0
```

마지막 줄은 설치 프로그램(`build/AdvancedMerge_Setup.exe`)을 만듭니다.

소스 파일을 더하면 `CMakeLists.txt`와 `AdvancedMerge.vcxproj` 두 곳에 넣어야 합니다.

## 실행

```
AdvancedMerge.exe <왼쪽> <오른쪽>                    파일이나 폴더 비교
AdvancedMerge.exe --wait <왼쪽> <오른쪽>             창이 닫힐 때까지 기다림
AdvancedMerge.exe --merge <왼쪽> <기준> <오른쪽> --output <결과>
AdvancedMerge.exe --git <폴더>                       저장소 화면
AdvancedMerge.exe --report <결과.html> <왼쪽> <오른쪽>
AdvancedMerge.exe --register, --unregister           우클릭 메뉴 등록과 해제
```

종료 코드는 두 파일이 같거나 병합을 마쳤으면 0, 다르거나 충돌이 남았으면 1입니다. 설정 창의 연동에서 Git의 비교 도구와 병합 도구로 등록할 수 있습니다.

설정 창의 편집과 저장에서 merge 기록을 켜면 합친 줄 옆에 색 띠가 생기고, 아래 창의 "합친 내용"에 언제 무엇을 합쳤는지 쌓입니다. 거기서 하나만 골라 되돌리거나 merge 전 파일과 나란히 볼 수 있습니다. 처음에는 꺼져 있습니다. 기록은 이 PC의 `%APPDATA%\AdvancedMerge\merges`에만 있고, "모두 확인함"을 누르거나 30일이 지나면 지워집니다. 3-way 병합은 기록하지 않습니다.

한글이 깨지지 않도록 고치지 않은 줄은 바이트까지 원래대로 저장합니다. 영문만 있던 파일에 한글이 들어오면 반대쪽 파일의 인코딩을 따르고, 양쪽 모두 영문이었으면 Visual Studio가 바르게 읽는 CP949로 저장합니다. 지금 인코딩으로 쓸 수 없는 글자가 있으면 저장을 멈추고 줄 번호를 알려 줍니다.

서버에 로그인하는 창은 Git for Windows에 들어 있는 Git Credential Manager가 띄우고, 비밀번호와 토큰은 Windows 자격 증명 관리자에 보관됩니다. AdvancedMerge는 비밀번호를 받거나 저장하지 않습니다. 다른 계정으로 바꾸려면 저장소 화면 왼쪽의 원격 이름을 우클릭합니다.

변수나 함수 이름을 누르면 양쪽 파일에서 같은 이름에 네모가 쳐집니다. 이름이 같은지만 보므로 서로 다른 함수에 있는 같은 이름의 변수도 함께 표시됩니다. 주석과 문자열 안은 빼고 셉니다.

비교 중인 파일을 다른 프로그램이 저장하면 1초 안에 코드 위에 알림 줄이 나옵니다. 묻지 않고 다시 읽게 하려면 알림 줄의 "앞으로 자동으로"를 누르거나 설정 창의 편집과 저장에서 켭니다. 저장하지 않은 편집이 있을 때는 자동으로 읽지 않습니다.

스크롤과 단추의 움직임은 설정 창의 화면에서 끄거나 약하게 할 수 있습니다.

왼쪽에 최신본을 두고 비교한다면 설정 창의 화면에서 "왼쪽이 최신본"을 켭니다. 추가와 삭제의 기호와 색이 바뀌고, 저장소 화면에서 여는 비교도 최신본이 왼쪽에 놓입니다.

설정은 `%APPDATA%\AdvancedMerge\settings.ini`에 저장됩니다.

## 단축키

| 키 | 동작 |
| --- | --- |
| F7, F8 | 이전 차이, 다음 차이 |
| Alt+←, Alt+→ | 왼쪽으로 복사, 오른쪽으로 복사 |
| Alt+Shift+←, Alt+Shift+→ | 커서가 있는 줄(고른 줄)만 왼쪽, 오른쪽으로 복사 |
| Ctrl+Z, Ctrl+Y | 되돌리기, 다시 하기 |
| Ctrl+1, 2, 3 | 전체 코드, diff 코드만, diff근처 코드 |
| Ctrl+L | 편집 잠금 켜고 끄기 |
| Ctrl+F, Ctrl+H | 찾기, 바꾸기. 폴더 비교에서 Ctrl+F는 이름 거르기 |
| F3, Shift+F3 | 다음 찾기, 이전 찾기 |
| Ctrl+G | 줄 번호로 가기 |
| Ctrl+M | 줄 직접 맞추기 |
| Ctrl+Tab, Ctrl+W | 다음 탭, 탭 닫기 |
| Ctrl+S | 저장 |
| Ctrl+휠, Ctrl+더하기, Ctrl+빼기 | 확대, 축소 |
| Ctrl+0 | 원래 크기 |
| Ctrl+F7, Ctrl+F8 | 폴더 목록의 이전 다른 파일, 다음 다른 파일 |
| F5 | 다시 읽기 |
| Shift+휠 | 가로 스크롤 |

유지보수와 이어서 개발하는 방법은 [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)에 있습니다. 앞으로 만들 기능까지 담은 전체 명세는 [docs/SPEC.md](docs/SPEC.md)에 있습니다.
