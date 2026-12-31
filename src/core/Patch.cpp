// 변경 내용 풀기의 구현

#include "Patch.h"

#include "Process.h"
#include "TextFile.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

// 한 파일에서 보여 줄 줄의 한도. 자동으로 만들어진 거대한 파일이 화면을 멈추지 않게 한다.
static const size_t MAX_LINES = 5000;
static const size_t MAX_ALL_LINES = 60000;

// 이보다 긴 줄에서는 달라진 글자를 찾지 않는다
static const size_t MAX_WORD_LINE = 2000;

static bool StartsWith(const std::string& text, const char* prefix)
{
    return text.compare(0, strlen(prefix), prefix) == 0;
}

// Git 은 이름에 특수 문자가 있으면 따옴표로 감싸고 \t, \" 나 여덟 진수로 적는다
static std::wstring ReadPath(std::string text)
{
    std::string path;

    while (!text.empty() && (text.back() == '\t' || text.back() == '\r'))
    {
        text.pop_back();
    }
    if (text.empty() || text[0] != '"')
    {
        path = text;
    }
    else
    {
        for (size_t i = 1; i + 1 < text.size(); ++i)
        {
            if (text[i] != '\\')
            {
                path.push_back(text[i]);
                continue;
            }
            ++i;
            if (text[i] >= '0' && text[i] <= '7' && i + 3 < text.size())
            {
                path.push_back(static_cast<char>(strtol(text.substr(i, 3).c_str(), nullptr, 8)));
                i += 2;
            }
            else if (text[i] == 't')
            {
                path.push_back('\t');
            }
            else if (text[i] == 'n')
            {
                path.push_back('\n');
            }
            else
            {
                path.push_back(text[i]);
            }
        }
    }
    return Utf8ToWide(path);
}

// a/ 나 b/ 를 뗀다
static std::wstring RemoveSide(const std::wstring& path)
{
    if (path.size() > 2 && path[1] == L'/')
    {
        return path.substr(2);
    }
    return path;
}

// 이어진 삭제와 추가를 차례로 짝지어 달라진 글자를 찾는다
static void FindWords(PatchFile& file)
{
    size_t i = 0;

    while (i < file.lines.size())
    {
        size_t removed = i;
        while (i < file.lines.size() && file.lines[i].kind == PATCH_REMOVED)
        {
            ++i;
        }
        size_t added = i;
        while (i < file.lines.size() && file.lines[i].kind == PATCH_ADDED)
        {
            ++i;
        }
        if (i == removed)
        {
            ++i;
            continue;
        }

        // 줄 수가 다르면 무엇끼리 짝인지 알 수 없다. 억지로 맞추면 줄 전체가 칠해져 더 어지럽다.
        if (added - removed != i - added)
        {
            continue;
        }
        for (size_t k = 0; k < added - removed; ++k)
        {
            PatchLine& before = file.lines[removed + k];
            PatchLine& after = file.lines[added + k];
            if (before.text == after.text)
            {
                before.text += L"   (줄바꿈 문자만 다름)";
                after.text += L"   (줄바꿈 문자만 다름)";
            }
            else if (before.text.size() < MAX_WORD_LINE && after.text.size() < MAX_WORD_LINE)
            {
                CDiffEngine::CompareWords(before.text, after.text, before.words, after.words);
            }
        }
    }
}

// 줄들을 한 파일로 이어 붙여 인코딩을 판단한다. 한 줄만 보고는 CP949 인지 알기 어렵다.
static void Decode(PatchFile& file, const std::vector<std::string>& texts)
{
    CTextFile decoder;
    std::string all;

    for (const std::string& text : texts)
    {
        size_t length = text.size();
        while (length > 0 && text[length - 1] == '\r')
        {
            --length;
        }

        // 줄 가운데의 \r 도 줄을 나누므로 공백으로 바꾼다. 줄 수가 달라지면 안 된다.
        std::string line = text.substr(0, length);
        std::replace(line.begin(), line.end(), '\r', ' ');
        all += line + "\n";
    }
    decoder.Parse(all);
    for (size_t i = 0; i < file.lines.size() && i < decoder.lines.size(); ++i)
    {
        file.lines[i].text = decoder.lines[i].text;
    }
}

std::vector<PatchFile> ParsePatch(const std::string& patch)
{
    std::vector<PatchFile> files;
    std::vector<std::string> texts;
    size_t at = 0;
    int oldLine = 0;
    int newLine = 0;

    // 지금 묶음에서 아직 나와야 할 줄의 수. 내용이 "--- " 로 시작하는 줄을 머리글로 착각하지 않게 한다.
    int oldRest = 0;
    int newRest = 0;
    size_t count = 0;

    while (at < patch.size())
    {
        size_t end = patch.find('\n', at);
        if (end == std::string::npos)
        {
            end = patch.size();
        }
        std::string line = patch.substr(at, end - at);
        at = end + 1;

        if ((oldRest > 0 || newRest > 0) && !files.empty())
        {
            PatchFile& file = files.back();
            PatchLine item;
            char mark = ' ';
            if (!line.empty())
            {
                mark = line[0];
                line.erase(0, 1);
            }
            if (mark == '\\')
            {
                continue;
            }
            if (mark == '+')
            {
                item.kind = PATCH_ADDED;
                item.newLine = newLine++;
                --newRest;
                ++file.added;
            }
            else if (mark == '-')
            {
                item.kind = PATCH_REMOVED;
                item.oldLine = oldLine++;
                --oldRest;
                ++file.removed;
            }
            else
            {
                item.oldLine = oldLine++;
                item.newLine = newLine++;
                --oldRest;
                --newRest;
            }
            ++count;
            if (file.lines.size() >= MAX_LINES || count > MAX_ALL_LINES)
            {
                file.isCut = true;
                continue;
            }
            file.lines.push_back(item);
            texts.push_back(line);
            continue;
        }

        if (StartsWith(line, "diff --git "))
        {
            if (!files.empty())
            {
                Decode(files.back(), texts);
                FindWords(files.back());
            }
            texts.clear();
            files.push_back(PatchFile());

            // 내용이 바뀌지 않은 파일은 아래 줄들이 없어 여기서 이름을 얻어야 한다. 두 이름이 같으면 가운데서 나뉜다.
            std::string names = line.substr(11);
            files.back().path = RemoveSide(ReadPath(names.substr(names.size() / 2 + 1)));
            continue;
        }
        if (files.empty())
        {
            continue;
        }

        PatchFile& file = files.back();
        if (StartsWith(line, "new file"))
        {
            file.state = L'A';
        }
        else if (StartsWith(line, "deleted file"))
        {
            file.state = L'D';
        }
        else if (StartsWith(line, "rename from "))
        {
            file.state = L'R';
            file.oldPath = ReadPath(line.substr(12));
        }
        else if (StartsWith(line, "rename to "))
        {
            file.path = ReadPath(line.substr(10));
        }
        else if (StartsWith(line, "Binary files ") || StartsWith(line, "GIT binary patch"))
        {
            file.isBinary = true;
        }
        else if (StartsWith(line, "--- ") && line != "--- /dev/null")
        {
            file.path = RemoveSide(ReadPath(line.substr(4)));
        }
        else if (StartsWith(line, "+++ ") && line != "+++ /dev/null")
        {
            file.path = RemoveSide(ReadPath(line.substr(4)));
        }
        else if (StartsWith(line, "@@ "))
        {
            // @@ -시작,수 +시작,수 @@ 함수 이름. 수가 1 이면 생략된다.
            const char* text = line.c_str() + 4;
            char* next = nullptr;
            oldLine = strtol(text, &next, 10);
            oldRest = 1;
            newRest = 1;
            if (*next == ',')
            {
                oldRest = strtol(next + 1, &next, 10);
            }
            while (*next != '\0' && *next != '+')
            {
                ++next;
            }
            if (*next == '+')
            {
                newLine = strtol(next + 1, &next, 10);
                if (*next == ',')
                {
                    newRest = strtol(next + 1, &next, 10);
                }
            }

            size_t name = line.find("@@", 3);
            PatchLine item;
            item.kind = PATCH_BREAK;
            item.newLine = newLine;
            if (file.lines.size() < MAX_LINES && count < MAX_ALL_LINES)
            {
                file.lines.push_back(item);
                texts.push_back(std::string());
                if (name != std::string::npos && name + 3 < line.size())
                {
                    texts.back() = line.substr(name + 3);
                }
            }
        }
    }
    if (!files.empty())
    {
        Decode(files.back(), texts);
        FindWords(files.back());
    }
    return files;
}

PatchFile MakeNewFile(const std::wstring& path, const std::string& bytes)
{
    PatchFile file;
    CTextFile decoder;

    file.path = path;
    file.state = L'A';

    // Git 과 같은 기준이다. 앞부분에 널 글자가 있으면 글이 아니다.
    if (bytes.substr(0, 8000).find('\0') != std::string::npos)
    {
        file.isBinary = true;
        return file;
    }
    decoder.Parse(bytes);
    file.added = static_cast<int>(decoder.lines.size());
    for (size_t i = 0; i < decoder.lines.size(); ++i)
    {
        if (i >= MAX_LINES)
        {
            file.isCut = true;
            break;
        }
        PatchLine line;
        line.kind = PATCH_ADDED;
        line.newLine = static_cast<int>(i) + 1;
        line.text = decoder.lines[i].text;
        file.lines.push_back(line);
    }
    return file;
}
