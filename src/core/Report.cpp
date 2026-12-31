// HTML 보고서 만들기

#include "Report.h"

#include "Process.h"

// 차이 앞뒤로 함께 보여 줄 줄 수
static const int CONTEXT_ROWS = 3;

static const char STYLE[] =
    "<style>body{font:14px 'Malgun Gothic',sans-serif;margin:24px;color:#1e1e1e}table{border-collapse:collapse;width:100%;table-layout:fixed}"
    "td{font:13px Consolas,'D2Coding',monospace;white-space:pre-wrap;word-break:break-all;padding:1px 6px;vertical-align:top}"
    "td.n{width:52px;text-align:right;color:#777}tr.gap td{background:#eee;height:8px}.a{background:#e1effc}.d{background:#fdebe3}.m{background:#fff8dc}"
    ".i{background:#f3f3f5}b{font-weight:400;background:#f3df8e}table.f td{width:auto}th{text-align:left;padding:4px 6px;border-bottom:1px solid #ccc}</style>";

static std::string Escape(const std::wstring& text)
{
    std::wstring escaped;

    for (wchar_t c : text)
    {
        if (c == L'&')
        {
            escaped += L"&amp;";
        }
        else if (c == L'<')
        {
            escaped += L"&lt;";
        }
        else if (c == L'>')
        {
            escaped += L"&gt;";
        }
        else
        {
            escaped.push_back(c);
        }
    }
    return WideToUtf8(escaped);
}

static bool WriteReport(const std::wstring& path, const std::string& html)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD written = 0;

    if (file == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    WriteFile(file, html.data(), static_cast<DWORD>(html.size()), &written, nullptr);
    CloseHandle(file);
    return written == html.size();
}

static std::string MakeCell(const CDocument& document, const DiffRow& row, Side side, const std::vector<TextRange>& ranges, bool newLeft)
{
    // 순서는 RowKind 와 같다. 왼쪽이 최신본이면 추가와 삭제의 색을 바꾼다.
    static const char* const rightNew[] = { "", "m", "a", "d", "i" };
    static const char* const leftNew[] = { "", "m", "d", "a", "i" };
    const char* const* classes = rightNew;
    int line = row.line[side];
    std::string html;

    if (newLeft)
    {
        classes = leftNew;
    }
    if (line < 0)
    {
        return "<td class=n></td><td></td>";
    }

    const std::wstring& text = document.GetFile(side).lines[line].text;
    size_t from = 0;
    html = "<td class=n>" + std::to_string(line + 1) + "</td><td class='" + classes[row.kind] + "'>";
    for (const TextRange& range : ranges)
    {
        html += Escape(text.substr(from, range.begin - from)) + "<b>" + Escape(text.substr(range.begin, range.length)) + "</b>";
        from = range.begin + range.length;
    }
    return html + Escape(text.substr(from)) + "</td>";
}

bool SaveFileReport(const CDocument& document, const std::wstring& path, bool newLeft)
{
    const std::vector<DiffRow>& rows = document.GetRows();
    std::string html = "<!DOCTYPE html><meta charset=utf-8><title>비교 보고서</title>" + std::string(STYLE);
    int shown = 0;

    html += "<p>왼쪽 " + Escape(document.GetFile(SIDE_LEFT).GetPath()) + "<br>오른쪽 " + Escape(document.GetFile(SIDE_RIGHT).GetPath());
    html += "<br>차이 " + std::to_string(document.GetDiffCount()) + "곳</p><table>";
    for (const Hunk& hunk : document.GetHunks())
    {
        int begin = std::max(shown, hunk.rowBegin - CONTEXT_ROWS);
        int end = std::min(static_cast<int>(rows.size()), hunk.rowEnd + CONTEXT_ROWS);

        if (begin > shown)
        {
            html += "<tr class=gap><td colspan=4></td></tr>";
        }
        for (int i = begin; i < end; ++i)
        {
            const DiffRow& row = rows[i];
            std::vector<TextRange> ranges[SIDE_COUNT];

            if (row.kind == ROW_MODIFIED)
            {
                CDiffEngine::CompareWords(document.GetFile(SIDE_LEFT).lines[row.line[SIDE_LEFT]].text, document.GetFile(SIDE_RIGHT).lines[row.line[SIDE_RIGHT]].text, ranges[SIDE_LEFT], ranges[SIDE_RIGHT]);
            }
            html += "<tr>" + MakeCell(document, row, SIDE_LEFT, ranges[SIDE_LEFT], newLeft) + MakeCell(document, row, SIDE_RIGHT, ranges[SIDE_RIGHT], newLeft) + "</tr>\n";
        }
        shown = std::max(shown, end);
    }
    return WriteReport(path, html + "</table>");
}

bool SaveFolderReport(const std::wstring& left, const std::wstring& right, const std::vector<FolderEntry>& entries, const std::wstring& path, bool newLeft)
{
    std::string html = "<!DOCTYPE html><meta charset=utf-8><title>폴더 비교 보고서</title>" + std::string(STYLE);

    html += "<p>왼쪽 " + Escape(left) + "<br>오른쪽 " + Escape(right) + "</p><table class=f><tr><th>파일<th>결과<th>왼쪽 크기<th>오른쪽 크기</tr>";
    std::string leftColor = "d";
    std::string rightColor = "a";
    if (newLeft)
    {
        std::swap(leftColor, rightColor);
    }
    for (const FolderEntry& entry : entries)
    {
        std::string state;
        std::string color;

        if (entry.isFolder || entry.state == FOLDER_SAME || entry.state == FOLDER_PENDING)
        {
            continue;
        }
        switch (entry.state)
        {
        case FOLDER_LEFT_ONLY:
            state = "왼쪽에만 있음";
            color = leftColor;
            break;
        case FOLDER_RIGHT_ONLY:
            state = "오른쪽에만 있음";
            color = rightColor;
            break;
        case FOLDER_ERROR:
            state = "읽지 못함";
            break;
        default:
            state = "다름";
            color = "m";
            break;
        }
        html += "<tr class='" + color + "'><td>" + Escape(entry.path) + "<td>" + state;
        for (int side = SIDE_LEFT; side < SIDE_COUNT; ++side)
        {
            html += "<td>";
            if (entry.exists[side])
            {
                html += std::to_string(entry.size[side]);
            }
        }
        html += "</tr>\n";
    }
    return WriteReport(path, html + "</table>");
}
