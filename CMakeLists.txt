# Visual Studio 2022 에서는 "로컬 폴더 열기" 로 이 폴더를 열면 바로 빌드된다.
# 명령줄: cmake -B build && cmake --build build --config Release
cmake_minimum_required(VERSION 3.20)
project(AdvancedMerge LANGUAGES CXX RC)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 실행 파일 하나만 복사해도 돌아가도록 런타임을 안에 넣는다
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

add_compile_definitions(UNICODE _UNICODE NOMINMAX _WIN32_WINNT=0x0A00 WINVER=0x0A00 _CRT_SECURE_NO_WARNINGS)
if(MSVC)
    add_compile_options(/utf-8 /W4)
else()
    add_compile_options(-Wall -Wextra)
    add_link_options(-static)
endif()

# 화면과 무관한 비교 엔진. 시험 프로그램과 함께 쓴다.
add_library(core STATIC
    src/core/Syntax.cpp
    src/core/TextFile.cpp
    src/core/DiffEngine.cpp
    src/core/Document.cpp
    src/core/FolderCompare.cpp
    src/core/MergeEngine.cpp
    src/core/MergeLog.cpp
    src/core/GitState.cpp
    src/core/Patch.cpp
    src/core/Process.cpp
    src/core/GitSetup.cpp
    src/core/Report.cpp)

add_executable(AdvancedMerge WIN32
    src/view/Canvas.cpp
    src/view/CompareView.cpp
    src/view/FolderView.cpp
    src/view/Logo.cpp
    src/view/Motion.cpp
    src/view/PatchView.cpp
    src/view/Theme.cpp
    src/view/Ui.cpp
    src/app/CrashLog.cpp
    src/app/Dialogs.cpp
    src/app/DiskWatch.cpp
    src/app/FilePage.cpp
    src/app/FolderPage.cpp
    src/app/CommandIcon.cpp
    src/app/GitAction.cpp
    src/app/StatusPanel.cpp
    src/core/SystemMonitor.cpp
    src/view/Icons.cpp
    src/view/PixelIcons.cpp
    src/app/MenuWindow.cpp
    src/app/WindowFrame.cpp
    src/app/GitPage.cpp
    src/app/GitShare.cpp
    src/app/MergePage.cpp
    src/app/Recovery.cpp
    src/app/Main.cpp
    src/app/MainWindow.cpp
    src/app/Settings.cpp
    src/app/SettingsWindow.cpp
    src/app/ShellMenu.cpp
    res/AdvancedMerge.rc)

# 매니페스트는 리소스 파일에 직접 넣으므로 링커가 만드는 것은 끈다
if(MSVC)
    target_link_options(AdvancedMerge PRIVATE /MANIFEST:NO)
endif()
if(MINGW)
    target_link_options(AdvancedMerge PRIVATE -municode)
endif()
target_link_libraries(AdvancedMerge PRIVATE core d2d1 dwrite comctl32 comdlg32 dbghelp dwmapi imm32 mpr shell32 ole32 uuid)

add_executable(CoreTest tests/CoreTest.cpp)
target_link_libraries(CoreTest PRIVATE core)
if(MINGW)
    # 시험 프로그램은 일반 main 을 쓴다
    target_link_options(CoreTest PRIVATE -mconsole)
endif()

enable_testing()
add_test(NAME CoreTest COMMAND CoreTest)

# Windows 11 의 첫 우클릭 메뉴용 DLL 과 그 시험 프로그램
add_library(AdvancedMergeShell SHARED src/shell/ShellExtension.cpp src/shell/ShellExtension.def)
set_target_properties(AdvancedMergeShell PROPERTIES PREFIX "")
target_link_libraries(AdvancedMergeShell PRIVATE shlwapi shell32 ole32 uuid)

add_executable(ShellTest tests/ShellTest.cpp)
target_link_libraries(ShellTest PRIVATE shell32 ole32 uuid)
if(MINGW)
    target_link_options(ShellTest PRIVATE -mconsole -municode)
endif()

# 저장소 만들기와 공유폴더 올리기 시험. Git for Windows 가 있어야 한다.
add_executable(GitTest tests/GitTest.cpp)
target_link_libraries(GitTest PRIVATE core mpr shell32 ole32 uuid)
if(MINGW)
    target_link_options(GitTest PRIVATE -mconsole -municode)
endif()
