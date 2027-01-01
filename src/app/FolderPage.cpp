// CFolderPage 의 구현

#include "FolderPage.h"

#include "../core/Report.h"

#include <shellapi.h>
#include <shlobj.h>

CFolderPage::CFolderPage(IHost& host) : CPage(host), m_view(host.GetCanvas(), host.GetUi(), host.GetSettings())
{
    m_skipBuildFiles = host.GetSettings().skipBuildFiles;
}

void CFolderPage::OpenSide(Side side, const std::wstring& path)
{
    std::wstring folder = path;

    // 끝의 구분 기호를 떼되 C:\ 같은 드라이브 이름은 남겨 둔다
    while (folder.size() > 3 && (folder.back() == L'\\' || folder.back() == L'/'))
    {
        folder.pop_back();
    }
    m_roots[side] = folder;
    m_view.Reset();
    Start();
}

void CFolderPage::Start()
{
    if (m_roots[SIDE_LEFT].empty() || m_roots[SIDE_RIGHT].empty())
    {
        return;
    }
    m_skipBuildFiles = m_host.GetSettings().skipBuildFiles;
    m_compare.Start(m_roots[SIDE_LEFT], m_roots[SIDE_RIGHT], m_skipBuildFiles, m_host.GetWindow(), WM_PAGE_RESULT, id);
    m_host.Redraw();
}

const std::vector<FolderEntry>& CFolderPage::GetEntries() const
{
    return m_compare.GetEntries();
}

int CFolderPage::GetRevision() const
{
    return m_revision;
}

void CFolderPage::OnResult()
{
    m_compare.Update();
    m_view.SetEntries(m_compare.GetEntries());
    ++m_revision;
    m_host.Redraw();
}

void CFolderPage::OnSettings()
{
    if (m_skipBuildFiles != m_host.GetSettings().skipBuildFiles)
    {
        Start();
    }
}

std::wstring CFolderPage::GetTitle() const
{
    std::wstring left = GetFileName(m_roots[SIDE_LEFT]);
    std::wstring right = GetFileName(m_roots[SIDE_RIGHT]);

    if (left == right || right.empty())
    {
        return left;
    }
    if (left.empty())
    {
        return right;
    }
    return left + L" / " + right;
}

IconId CFolderPage::GetIcon() const
{
    return ICON_FOLDER;
}

bool CFolderPage::GetPaths(std::wstring& left, std::wstring& right) const
{
    left = m_roots[SIDE_LEFT];
    right = m_roots[SIDE_RIGHT];
    return true;
}

void CFolderPage::SetRect(const D2D1_RECT_F& rect)
{
    m_rect = rect;
    m_view.SetRect(rect);
}

void CFolderPage::DrawTools(float& x, float y)
{
    CUi& ui = m_host.GetUi();
    FolderFilter filter = m_view.GetFilter();

    ui.ToolSeparator(x, y);
    ui.ToolButton(x, y, ICON_NONE, L"모두", CMD_FILTER_ALL, L"모든 파일 보기", true, filter == FOLDER_SHOW_ALL);
    ui.ToolButton(x, y, ICON_NONE, L"다른 것만", CMD_FILTER_DIFFERENT, L"다르거나 한쪽에만 있는 파일 보기", true, filter == FOLDER_SHOW_DIFFERENT);
    ui.ToolButton(x, y, ICON_NONE, L"한쪽에만", CMD_FILTER_ONE_SIDE, L"한쪽에만 있는 파일 보기", true, filter == FOLDER_SHOW_ONE_SIDE);
}

void CFolderPage::Draw()
{
    m_view.Draw();
}

bool CFolderPage::OnMouseDown(float x, float y, int clicks, bool)
{
    if (clicks == 2 && m_view.IsOnRow(x, y))
    {
        OpenSelected();
        return true;
    }
    return m_view.OnMouseDown(x, y);
}

bool CFolderPage::OnMouseMove(float x, float y, bool pressed)
{
    return m_view.OnMouseMove(x, y, pressed);
}

void CFolderPage::OnMouseUp()
{
    m_view.OnMouseUp();
}

void CFolderPage::OnWheel(float notches, bool)
{
    m_view.ScrollBy(-notches * 3.0f);
}

void CFolderPage::OnContextMenu(float x, float y)
{
    static const int commands[] = { CMD_FOLDER_OPEN, CMD_NONE, CMD_FOLDER_COPY_RIGHT, CMD_FOLDER_COPY_LEFT, CMD_NONE, CMD_FOLDER_DELETE_LEFT, CMD_FOLDER_DELETE_RIGHT };
    static const wchar_t* const names[] = { L"열기\tEnter", L"", L"오른쪽 폴더로 복사\tAlt+→", L"왼쪽 폴더로 복사\tAlt+←", L"", L"왼쪽에서 지우기", L"오른쪽에서 지우기" };

    if (!m_view.IsOnRow(x, y))
    {
        return;
    }
    m_view.OnMouseDown(x, y);
    m_view.OnMouseUp();
    m_host.Redraw();

    HMENU menu = CreatePopupMenu();
    for (size_t i = 0; i < ARRAYSIZE(commands); ++i)
    {
        UINT flags = MF_STRING;
        if (commands[i] == CMD_NONE)
        {
            flags = MF_SEPARATOR;
        }
        else if (!IsEnabled(commands[i]))
        {
            flags = MF_STRING | MF_GRAYED;
        }
        AppendMenuW(menu, flags, commands[i], names[i]);
    }
    OnCommand(m_host.ShowMenu(menu), 0);
}

bool CFolderPage::OnKey(WPARAM key, bool, bool)
{
    switch (key)
    {
    case VK_UP:
        m_view.MoveSelection(-1);
        return true;
    case VK_DOWN:
        m_view.MoveSelection(1);
        return true;
    case VK_LEFT:
        m_view.ToggleSelected(false);
        return true;
    case VK_RIGHT:
        m_view.ToggleSelected(true);
        return true;
    case VK_PRIOR:
        m_view.ScrollPage(-1);
        return true;
    case VK_NEXT:
        m_view.ScrollPage(1);
        return true;
    case VK_RETURN:
        OpenSelected();
        return true;
    default:
        return false;
    }
}

void CFolderPage::OpenSelected()
{
    const FolderEntry* entry = m_view.GetSelected();

    if (entry == nullptr)
    {
        return;
    }
    if (entry->isFolder)
    {
        m_view.FlipSelected();
        m_host.Redraw();
        return;
    }
    OpenEntry(entry->path);
}

void CFolderPage::OpenEntry(const std::wstring& path)
{
    for (const FolderEntry& entry : m_compare.GetEntries())
    {
        if (entry.path != path || entry.isFolder)
        {
            continue;
        }

        std::wstring paths[SIDE_COUNT];
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            if (entry.exists[side])
            {
                paths[side] = m_roots[side] + L"\\" + entry.path;
            }
        }
        m_host.OpenPair(paths[SIDE_LEFT], paths[SIDE_RIGHT]);
        return;
    }
}

void CFolderPage::OpenNext(int direction)
{
    if (m_view.SelectDifferent(direction))
    {
        OpenSelected();
    }
    else
    {
        m_host.SetMessage(L"더 볼 파일이 없습니다");
    }
}

// 고른 파일이나 폴더에서 다른 것만 반대쪽으로 복사한다. 무엇이 바뀌는지 먼저 보여 준다.
void CFolderPage::CopySelected(Side from)
{
    const FolderEntry* selected = m_view.GetSelected();
    Side to = SIDE_RIGHT;
    std::wstring target = L"오른쪽";
    std::vector<std::wstring> paths;
    int created = 0;
    int replaced = 0;
    int failed = 0;

    if (from == SIDE_RIGHT)
    {
        to = SIDE_LEFT;
        target = L"왼쪽";
    }
    if (selected == nullptr)
    {
        return;
    }
    for (const FolderEntry& entry : m_compare.GetEntries())
    {
        bool inside = entry.path == selected->path || (selected->isFolder && entry.path.compare(0, selected->path.size() + 1, selected->path + L"\\") == 0);
        if (!inside || entry.isFolder || !entry.exists[from] || entry.state == FOLDER_SAME)
        {
            continue;
        }
        paths.push_back(entry.path);
        if (entry.exists[to])
        {
            ++replaced;
        }
        else
        {
            ++created;
        }
    }
    if (paths.empty())
    {
        m_host.SetMessage(L"복사할 다른 파일이 없습니다");
        return;
    }

    std::wstring text = target + L" 폴더로 복사합니다.\n\n새로 만들기 " + std::to_wstring(created) + L"개\n덮어쓰기 " + std::to_wstring(replaced) + L"개\n\n" + m_roots[to];
    if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_OKCANCEL | MB_ICONQUESTION) != IDOK)
    {
        return;
    }
    for (const std::wstring& path : paths)
    {
        std::wstring destination = m_roots[to] + L"\\" + path;
        std::wstring folder = destination.substr(0, destination.find_last_of(L'\\'));

        SHCreateDirectoryExW(nullptr, folder.c_str(), nullptr);
        if (!CopyFileW((m_roots[from] + L"\\" + path).c_str(), destination.c_str(), FALSE))
        {
            ++failed;
        }
    }
    if (failed > 0)
    {
        m_host.ShowError(std::to_wstring(failed) + L"개 파일은 복사하지 못했습니다. 읽기 전용이거나 다른 프로그램이 쓰고 있는지 확인해 주십시오.");
    }
    Start();
}

void CFolderPage::DeleteSelected(Side side)
{
    const FolderEntry* selected = m_view.GetSelected();
    if (selected == nullptr)
    {
        return;
    }

    // 휴지통으로 보내는 함수는 경로 끝에 널 글자가 두 개 있어야 한다
    std::wstring path = m_roots[side] + L"\\" + selected->path;
    std::wstring text = L"휴지통으로 보냅니다.\n" + path;
    if (MessageBoxW(m_host.GetWindow(), text.c_str(), L"AdvancedMerge", MB_OKCANCEL | MB_ICONWARNING | MB_DEFBUTTON2) != IDOK)
    {
        return;
    }

    SHFILEOPSTRUCTW operation = {};
    path.push_back(L'\0');
    operation.hwnd = m_host.GetWindow();
    operation.wFunc = FO_DELETE;
    operation.pFrom = path.c_str();

    // 네트워크 폴더에는 휴지통이 없다. 그때는 완전히 지워진다고 Windows 가 다시 물어보게 한다.
    operation.fFlags = FOF_ALLOWUNDO | FOF_WANTNUKEWARNING;
    SHFileOperationW(&operation);
    Start();
}

bool CFolderPage::IsEnabled(int command) const
{
    const FolderEntry* selected = m_view.GetSelected();

    switch (command)
    {
    case CMD_PREVIOUS:
    case CMD_NEXT:
    case CMD_PREVIOUS_FILE:
    case CMD_NEXT_FILE:
    case CMD_RELOAD:
    case CMD_SWAP:
    case CMD_REPORT:
    case CMD_FILTER_ALL:
    case CMD_FILTER_DIFFERENT:
    case CMD_FILTER_ONE_SIDE:
        return true;
    case CMD_FOLDER_OPEN:
        return selected != nullptr;
    case CMD_COPY_LEFT:
    case CMD_FOLDER_COPY_LEFT:
    case CMD_FOLDER_DELETE_RIGHT:
        return selected != nullptr && selected->exists[SIDE_RIGHT];
    case CMD_COPY_RIGHT:
    case CMD_FOLDER_COPY_RIGHT:
    case CMD_FOLDER_DELETE_LEFT:
        return selected != nullptr && selected->exists[SIDE_LEFT];
    default:
        return false;
    }
}

bool CFolderPage::OnCommand(int command, int)
{
    if (!IsEnabled(command))
    {
        return false;
    }
    switch (command)
    {
    case CMD_PREVIOUS:
        m_view.SelectDifferent(-1);
        break;
    case CMD_NEXT:
        m_view.SelectDifferent(1);
        break;
    case CMD_PREVIOUS_FILE:
        OpenNext(-1);
        break;
    case CMD_NEXT_FILE:
        OpenNext(1);
        break;
    case CMD_RELOAD:
        Start();
        break;
    case CMD_SWAP:
        std::swap(m_roots[SIDE_LEFT], m_roots[SIDE_RIGHT]);
        Start();
        break;
    case CMD_REPORT:
    {
        std::wstring path = AskSaveFile(m_host.GetWindow(), L"폴더 비교 보고서.html", L"HTML 파일\0*.html\0");
        if (!path.empty() && !SaveFolderReport(m_roots[SIDE_LEFT], m_roots[SIDE_RIGHT], m_compare.GetEntries(), path, m_host.GetSettings().newLeft))
        {
            m_host.ShowError(L"보고서를 저장하지 못했습니다.\n" + path);
        }
        break;
    }
    case CMD_FILTER_ALL:
        m_view.SetFilter(FOLDER_SHOW_ALL);
        break;
    case CMD_FILTER_DIFFERENT:
        m_view.SetFilter(FOLDER_SHOW_DIFFERENT);
        break;
    case CMD_FILTER_ONE_SIDE:
        m_view.SetFilter(FOLDER_SHOW_ONE_SIDE);
        break;
    case CMD_FOLDER_OPEN:
        OpenSelected();
        break;
    case CMD_COPY_LEFT:
    case CMD_FOLDER_COPY_LEFT:
        CopySelected(SIDE_RIGHT);
        break;
    case CMD_COPY_RIGHT:
    case CMD_FOLDER_COPY_RIGHT:
        CopySelected(SIDE_LEFT);
        break;
    case CMD_FOLDER_DELETE_LEFT:
        DeleteSelected(SIDE_LEFT);
        break;
    case CMD_FOLDER_DELETE_RIGHT:
        DeleteSelected(SIDE_RIGHT);
        break;
    }
    m_host.Redraw();
    return true;
}

std::wstring CFolderPage::GetIssueText() const
{
    if (m_roots[SIDE_LEFT].empty() || m_roots[SIDE_RIGHT].empty())
    {
        return L"반대쪽 폴더를 여십시오";
    }
    return m_view.GetSummary();
}

std::wstring CFolderPage::GetPositionText() const
{
    if (IsBusy())
    {
        return L"비교하고 있습니다";
    }
    return std::wstring();
}

bool CFolderPage::IsBusy() const
{
    return m_compare.IsRunning();
}

void CFolderPage::SetNameFilter(const std::wstring& text)
{
    m_view.SetNameFilter(text);
    m_host.Redraw();
}
