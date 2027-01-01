// 파일 고르기, 폴더 고르기, 한 줄 입력 창

#include "Page.h"

#include <commdlg.h>
#include <shobjidl.h>

std::wstring GetFileName(const std::wstring& path)
{
    size_t slash = path.find_last_of(L"\\/");

    if (slash == std::wstring::npos)
    {
        return path;
    }
    return path.substr(slash + 1);
}

bool IsFolderPath(const std::wstring& path)
{
    DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

std::wstring AskOpenFile(HWND owner, const wchar_t* title)
{
    std::wstring path(32768, L'\0');
    OPENFILENAMEW dialog = {};

    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrTitle = title;
    dialog.lpstrFilter = L"모든 파일\0*.*\0C/C++ 파일\0*.c;*.cpp;*.h;*.hpp;*.inl;*.rc\0";
    dialog.lpstrFile = &path[0];
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog))
    {
        return std::wstring();
    }
    path.resize(wcslen(path.c_str()));
    return path;
}

std::wstring AskSaveFile(HWND owner, const std::wstring& initial, const wchar_t* filter)
{
    std::wstring path = initial;
    OPENFILENAMEW dialog = {};

    path.resize(32768, L'\0');
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = &path[0];
    dialog.nMaxFile = static_cast<DWORD>(path.size());
    dialog.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog))
    {
        return std::wstring();
    }
    path.resize(wcslen(path.c_str()));
    return path;
}

std::wstring AskFolder(HWND owner, const wchar_t* title)
{
    ComRef<IFileOpenDialog> dialog;
    ComRef<IShellItem> item;
    DWORD options = 0;
    PWSTR path = nullptr;

    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(dialog.Put()))))
    {
        return std::wstring();
    }
    dialog->SetTitle(title);
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    if (FAILED(dialog->Show(owner)) || FAILED(dialog->GetResult(item.Put())) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
    {
        return std::wstring();
    }

    std::wstring folder = path;
    CoTaskMemFree(path);
    return folder;
}

void RevealPath(HWND owner, const std::wstring& path)
{
    std::wstring folder = path;

    if (path.empty())
    {
        return;
    }

    DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
    {
        std::wstring argument = L"/select,\"" + path + L"\"";
        ShellExecuteW(owner, L"open", L"explorer.exe", argument.c_str(), nullptr, SW_SHOWNORMAL);
        return;
    }
    while (GetFileAttributesW(folder.c_str()) == INVALID_FILE_ATTRIBUTES)
    {
        size_t slash = folder.find_last_of(L"\\/");
        if (slash == std::wstring::npos || slash == 0)
        {
            return;
        }
        folder.resize(slash);
    }

    // 이름이 겹치는 실행 파일이 대신 열리지 않도록 탐색기에 직접 넘긴다
    std::wstring argument = L"\"" + folder + L"\"";
    ShellExecuteW(owner, L"open", L"explorer.exe", argument.c_str(), nullptr, SW_SHOWNORMAL);
}

void SetClipboardText(HWND owner, const std::wstring& text)
{
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));

    if (memory == nullptr)
    {
        return;
    }
    memcpy(GlobalLock(memory), text.c_str(), (text.size() + 1) * sizeof(wchar_t));
    GlobalUnlock(memory);
    if (!OpenClipboard(owner))
    {
        GlobalFree(memory);
        return;
    }
    EmptyClipboard();
    SetClipboardData(CF_UNICODETEXT, memory);
    CloseClipboard();
}

struct TextDialog
{
    std::wstring title;
    std::wstring label;
    std::wstring text;
};

static INT_PTR CALLBACK TextDialogProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    TextDialog* dialog = reinterpret_cast<TextDialog*>(GetWindowLongPtrW(window, DWLP_USER));

    if (message == WM_INITDIALOG)
    {
        dialog = reinterpret_cast<TextDialog*>(lp);
        SetWindowLongPtrW(window, DWLP_USER, lp);
        SetWindowTextW(window, dialog->title.c_str());
        SetDlgItemTextW(window, 101, dialog->label.c_str());
        SetDlgItemTextW(window, 100, dialog->text.c_str());
        SendDlgItemMessageW(window, 100, EM_SETSEL, 0, -1);
        SetFocus(GetDlgItem(window, 100));
        return FALSE;
    }
    if (message == WM_COMMAND && LOWORD(wp) == IDOK)
    {
        std::wstring text(GetWindowTextLengthW(GetDlgItem(window, 100)) + 1, L'\0');
        GetDlgItemTextW(window, 100, &text[0], static_cast<int>(text.size()));
        text.resize(wcslen(text.c_str()));
        dialog->text = text;
        EndDialog(window, IDOK);
        return TRUE;
    }
    if (message == WM_COMMAND && LOWORD(wp) == IDCANCEL)
    {
        EndDialog(window, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}

bool AskText(HWND owner, const std::wstring& title, const std::wstring& label, std::wstring& text)
{
    TextDialog dialog = { title, label, text };

    if (DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(200), owner, TextDialogProc, reinterpret_cast<LPARAM>(&dialog)) != IDOK)
    {
        return false;
    }
    text = dialog.text;
    return true;
}
