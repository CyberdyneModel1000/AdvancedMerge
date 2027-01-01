// 탭 하나에 해당하는 화면의 공통 모양.
// 파일 비교, 폴더 비교, 병합, 저장소가 각각 이것을 물려받아 만들어진다.
// 창 틀(MainWindow)은 어떤 화면인지 모른 채 그리기, 마우스, 명령을 넘겨주기만 한다.

#pragma once

#include "Command.h"
#include "Settings.h"
#include "../view/Ui.h"

#include <windows.h>

#include <string>
#include <vector>

// 화면이 창 틀에 부탁할 수 있는 일
class IHost
{
public:
    virtual ~IHost()
    {
    }

    virtual HWND GetWindow() = 0;
    virtual CCanvas& GetCanvas() = 0;
    virtual CUi& GetUi() = 0;
    virtual Settings& GetSettings() = 0;
    virtual void Redraw() = 0;

    // 커서가 있는 줄만 다시 그린다. 이미 전체를 그리기로 되어 있으면 아무 일도 하지 않는다.
    virtual void RedrawLine() = 0;

    // 손을 뗀 지 2초가 되면 OnRest 를 부른다. 다시 부르면 처음부터 센다.
    virtual void StartRest() = 0;

    // 상태 줄에 잠깐 보여 줄 말
    virtual void SetMessage(const std::wstring& text) = 0;

    virtual void OpenPair(const std::wstring& left, const std::wstring& right) = 0;

    // 파일이 아닌 내용끼리 비교한다. 빈 쪽은 "없던 파일" 로 본다.
    virtual void OpenMemoryPair(const std::wstring& name, const std::string& left, const std::string& right, const std::wstring& leftName = std::wstring(), const std::wstring& rightName = std::wstring()) = 0;
    virtual void OpenMerge(const std::wstring& left, const std::wstring& base, const std::wstring& right, const std::wstring& output) = 0;

    // 마우스 자리에 메뉴를 띄우고 고른 번호를 돌려준다. 메뉴는 여기서 지운다.
    virtual int ShowMenu(HMENU menu) = 0;

    // 부품 바로 아래에 메뉴를 띄운다
    virtual int ShowMenuBelow(HMENU menu, const D2D1_RECT_F& rect) = 0;
    virtual void ShowError(const std::wstring& text) = 0;

    // 상태 패널이 화면을 덮고 있는지. 그동안은 입력 칸 같은 진짜 창을 숨겨야 한다.
    virtual bool IsCovered() const = 0;
};

class CPage
{
public:
    explicit CPage(IHost& host) : m_host(host)
    {
    }

    virtual ~CPage()
    {
    }

    virtual std::wstring GetTitle() const = 0;
    virtual IconId GetIcon() const = 0;

    virtual bool IsModified() const
    {
        return false;
    }

    // 경로 칸에 보여 줄 두 경로. 경로 칸이 필요 없는 화면이면 false
    virtual bool GetPaths(std::wstring&, std::wstring&) const
    {
        return false;
    }

    // 두 경로로 나타낼 수 없는 화면이 대표로 여는 폴더. 비어 있으면 왼쪽 파일이 있는 곳이다.
    virtual std::wstring GetFolder() const
    {
        return std::wstring();
    }

    // 도구 모음에서 이 화면에만 있는 단추를 그린다
    virtual void DrawTools(float&, float)
    {
    }

    virtual void SetRect(const D2D1_RECT_F& rect)
    {
        m_rect = rect;
    }

    virtual void Draw() = 0;

    // 커서가 있는 줄만 그린다. RedrawLine 을 쓰는 화면만 만든다.
    virtual void DrawLine()
    {
    }

    // 설정이나 테마가 바뀌었을 때
    virtual void OnSettings()
    {
    }

    // 처리했으면 true. 이어서 마우스를 놓을 때까지 움직임을 받는다.
    virtual bool OnMouseDown(float, float, int, bool)
    {
        return false;
    }

    virtual bool OnMouseMove(float, float, bool)
    {
        return false;
    }

    virtual void OnMouseUp()
    {
    }

    virtual void OnContextMenu(float, float)
    {
    }

    virtual void OnWheel(float, bool)
    {
    }

    virtual bool OnKey(WPARAM, bool, bool)
    {
        return false;
    }

    virtual void OnChar(wchar_t)
    {
    }

    virtual void OnFocus(bool)
    {
    }

    // 커서 깜빡임. 다시 그려야 하면 true
    virtual bool OnBlink()
    {
        return false;
    }

    // 0.5초마다 불린다. 진행 상황처럼 저절로 바뀌는 것이 있어 다시 그려야 하면 true
    virtual bool OnTick()
    {
        return false;
    }

    // 마우스가 그 자리에 있을 때의 모양
    virtual LPCWSTR GetCursorShape(float, float) const
    {
        return IDC_ARROW;
    }

    // 입력이 잠깐 멈췄을 때
    virtual void OnIdle()
    {
    }

    // 한참 손을 뗐을 때. 디스크에 쓰는 일은 여기서 한다.
    virtual void OnRest()
    {
    }

    virtual bool OnCommand(int, int)
    {
        return false;
    }

    virtual bool IsEnabled(int) const
    {
        return false;
    }

    // 이 화면이 탭 맨 앞에 나오거나 창으로 돌아왔을 때
    virtual void OnActivate()
    {
    }

    virtual void OnDeactivate()
    {
    }

    // 뒤쪽 스레드의 결과가 왔을 때
    virtual void OnResult()
    {
    }

    // 닫아도 되는지. 저장할 것이 있으면 물어본다.
    virtual bool CanClose()
    {
        return true;
    }

    // 문서 아래 줄의 왼쪽(차이 수)과 오른쪽(위치, 인코딩)
    virtual std::wstring GetIssueText() const
    {
        return std::wstring();
    }

    virtual std::wstring GetPositionText() const
    {
        return std::wstring();
    }

    virtual bool IsBusy() const
    {
        return false;
    }

    virtual bool GetCaretRect(D2D1_RECT_F&) const
    {
        return false;
    }

    int id = 0;

protected:
    IHost& m_host;
    D2D1_RECT_F m_rect = {};
};

// 뒤쪽 스레드가 결과를 알릴 때 창에 보내는 메시지. wParam 에 화면의 id 가 들어 있다.
const UINT WM_PAGE_RESULT = WM_APP + 3;

std::wstring GetFileName(const std::wstring& path);
bool IsFolderPath(const std::wstring& path);

// 파일 하나를 고르거나 저장할 곳을 정하는 창. 취소하면 빈 문자열
std::wstring AskOpenFile(HWND owner, const wchar_t* title);
std::wstring AskSaveFile(HWND owner, const std::wstring& initial, const wchar_t* filter);
std::wstring AskFolder(HWND owner, const wchar_t* title);

// 탐색기로 연다. 파일이면 그 파일을 고른 채로, 없는 경로면 남아 있는 가장 가까운 폴더를 연다.
void RevealPath(HWND owner, const std::wstring& path);

void SetClipboardText(HWND owner, const std::wstring& text);

// 글 한 줄을 받는 작은 창. 취소하면 false
bool AskText(HWND owner, const std::wstring& title, const std::wstring& label, std::wstring& text);
