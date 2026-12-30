# AdvancedMerge

Windows용 코드 비교 및 병합 프로그램입니다. C++20, Win32 API, Direct2D로 만들었습니다.

## 지금 되는 것

- 두 파일 비교. 비슷한 줄끼리 맞추고, 줄 안에서 달라진 단어를 강조
- 비교 스타일 두 가지(일반, 연결 띠)와 테마 17종(IDE, macOS, Windows 11 느낌의 다크와 라이트 포함), 차이 색상 직접 변경, 글꼴 선택
- 폴더 비교. 하위 폴더까지 내용으로 비교하고, 다른 것만 또는 한쪽에만 있는 것만 보기
- 전체 위치 막대, 현재 줄 상세 보기, 차이만 보기와 접힌 줄 펼치기
- 차이를 좌우로 복사, 되돌리기, 저장. 인코딩과 줄바꿈 형식은 그대로 유지
- 공백, 대소문자, 주석 차이 무시. 주석만 있는 줄의 추가와 삭제도 무시
- 파일과 폴더의 탐색기 우클릭으로 Compare Select 뒤 Compare with '파일명'

글자 직접 편집, 폴더 사이 복사, 탭, 찾기, 3-way 병합은 아직 없습니다.

## 빌드

Visual Studio 2022에서 `AdvancedMerge.sln`을 열고 Release, x64로 빌드합니다. 결과는 `bin\Release`에 생깁니다.

리눅스에서는 MinGW-w64로 만듭니다.

```
cmake -B build -DCMAKE_TOOLCHAIN_FILE=cmake-mingw.toolchain -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

소스 파일을 더하면 `CMakeLists.txt`와 `AdvancedMerge.vcxproj` 두 곳에 넣어야 합니다.

## 실행

```
AdvancedMerge.exe <왼쪽 파일 또는 폴더> <오른쪽 파일 또는 폴더>
AdvancedMerge.exe --register
AdvancedMerge.exe --unregister
```

`--register`는 우클릭 메뉴를 등록하고 `--unregister`는 지웁니다. 설정 창에서도 할 수 있습니다. 창을 닫을 때 종료 코드는 두 파일이 같으면 0, 다르면 1입니다.

설정은 `%APPDATA%\AdvancedMerge\settings.ini`에 저장됩니다.

## 단축키

| 키 | 동작 |
| --- | --- |
| F7, F8 | 이전 차이, 다음 차이 |
| Alt+←, Alt+→ | 왼쪽으로 복사, 오른쪽으로 복사 |
| Ctrl+Z, Ctrl+Y | 되돌리기, 다시 하기 |
| Ctrl+1, 2, 3 | 전체, 차이만, 차이와 주변 |
| Ctrl+W | 좌우 바꾸기 |
| Ctrl+S | 저장 |
| Ctrl+휠, Ctrl+더하기, Ctrl+빼기 | 확대, 축소 |
| Ctrl+0 | 원래 크기 |
| Ctrl+F7, Ctrl+F8 | 폴더 목록의 이전 다른 파일, 다음 다른 파일 |
| Esc | 폴더 목록으로 돌아가기 |
| F5 | 다시 읽기 |
| Shift+휠 | 가로 스크롤 |

유지보수와 이어서 개발하는 방법은 [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md)에 있습니다. 앞으로 만들 기능까지 담은 전체 명세는 [docs/SPEC.md](docs/SPEC.md)에 있습니다.
