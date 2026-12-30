// 비교 엔진과 파일 처리의 자동 시험. 화면 없이 콘솔에서 실행한다.
// 실패하면 어떤 항목인지 출력하고 종료 코드 1을 돌려준다.

#include "../src/core/Document.h"
#include "../src/core/FolderCompare.h"

#include <cstdio>
#include <random>

static int g_failed = 0;

static void Check(bool ok, const char* name)
{
    if (!ok)
    {
        ++g_failed;
        printf("FAIL %s\n", name);
    }
}

static bool WriteBytes(const std::wstring& path, const std::string& bytes)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD written = 0;

    WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
    return written == bytes.size();
}

static std::string ReadBytes(const std::wstring& path)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    std::string bytes(GetFileSize(file, nullptr), '\0');
    DWORD read = 0;

    ReadFile(file, &bytes[0], static_cast<DWORD>(bytes.size()), &read, nullptr);
    CloseHandle(file);
    return bytes;
}

// 읽었다가 그대로 쓰면 바이트가 하나도 달라지지 않아야 한다
static void TestRoundTrip()
{
    std::vector<std::string> samples =
    {
        "",
        "a",
        "a\r\nb\r\n",
        "a\nb",
        "a\r\nb\nc\rd",
        "\r\n\r\n",
        "\xEF\xBB\xBF" "abc\r\n",
        std::string("\xFF\xFE" "a\0\r\0\n\0", 8),
        std::string("\xFE\xFF" "\0a\0\n", 6),
        "\xED\x95\x9C\xEA\xB8\x80\n",
        "\xC7\xD1\xB1\xDB\r\n"
    };

    for (const std::string& sample : samples)
    {
        CTextFile file;
        std::string bytes;
        int badLine = 0;

        file.Parse(sample);
        Check(file.Encode(bytes, badLine), "encode");
        Check(bytes == sample, "round trip");
    }

    CTextFile korean;
    korean.Parse("\xC7\xD1\xB1\xDB\r\n");
    Check(korean.GetEncodingName() == L"CP949", "cp949 detect");
    Check(korean.lines[0].text == L"한글", "cp949 text");

    // CP949 에 없는 글자는 조용히 바꾸지 않고 줄 번호를 알려 줘야 한다
    std::string bytes;
    int badLine = -1;
    korean.lines[0].text = L"\x0E01";
    Check(!korean.Encode(bytes, badLine), "cp949 reject");
    Check(badLine == 0, "cp949 bad line");
}

// 행 목록을 한쪽씩 읽으면 원래 파일의 줄이 빠짐없이 순서대로 나와야 한다
static void CheckRows(const std::vector<DiffRow>& rows, size_t leftCount, size_t rightCount)
{
    int left = 0;
    int right = 0;

    for (const DiffRow& row : rows)
    {
        if (row.line[SIDE_LEFT] >= 0)
        {
            Check(row.line[SIDE_LEFT] == left, "left order");
            ++left;
        }
        if (row.line[SIDE_RIGHT] >= 0)
        {
            Check(row.line[SIDE_RIGHT] == right, "right order");
            ++right;
        }
    }
    Check(left == static_cast<int>(leftCount), "left count");
    Check(right == static_cast<int>(rightCount), "right count");
}

static void TestRandomDiff()
{
    std::mt19937 random(20261230);

    for (int round = 0; round < 2000; ++round)
    {
        std::vector<std::wstring> left;
        std::vector<std::wstring> right;
        DiffOptions options;
        CDiffEngine engine;
        int count = random() % 40;

        for (int i = 0; i < count; ++i)
        {
            left.push_back(L"value " + std::to_wstring(random() % 12) + L" = item(" + std::to_wstring(random() % 5) + L");");
        }
        for (const std::wstring& line : left)
        {
            int action = random() % 10;
            if (action == 0)
            {
                continue;
            }
            if (action == 1)
            {
                right.push_back(line + L" // new");
                continue;
            }
            if (action == 2)
            {
                right.push_back(L"inserted " + std::to_wstring(random() % 9));
            }
            right.push_back(line);
        }
        CheckRows(engine.Compare(left, right, options), left.size(), right.size());
    }
}

static void TestAlignment()
{
    std::vector<std::wstring> left = { L"    int width = GetWidth(first);", L"    int height = GetHeight(first);" };
    std::vector<std::wstring> right = { L"    Trace(start);", L"    int width = GetWidth(second);", L"    Trace(middle);", L"    int height = GetHeight(second);" };
    CDiffEngine engine;
    std::vector<DiffRow> rows = engine.Compare(left, right, DiffOptions());

    Check(rows.size() == 4, "align rows");
    Check(rows[0].kind == ROW_ADDED, "align added");
    Check(rows[1].line[SIDE_LEFT] == 0 && rows[1].line[SIDE_RIGHT] == 1, "align width");
    Check(rows[3].line[SIDE_LEFT] == 1 && rows[3].line[SIDE_RIGHT] == 3, "align height");
}

static void TestOptions()
{
    CDiffEngine engine;
    DiffOptions options;
    std::vector<std::wstring> left = { L"if (a == b)", L"Call(); // 이전" };
    std::vector<std::wstring> right = { L"if( A==B )", L"Call(); // 이후" };

    Check(engine.Compare(left, right, options).back().kind == ROW_MODIFIED, "comment counts");
    options.ignoreSpace = true;
    options.ignoreCase = true;
    options.ignoreComment = true;

    std::vector<DiffRow> rows = engine.Compare(left, right, options);
    Check(rows.size() == 2 && rows[0].kind == ROW_MINOR && rows[1].kind == ROW_MINOR, "minor");
}

static void TestWords()
{
    std::vector<TextRange> left;
    std::vector<TextRange> right;

    CDiffEngine::CompareWords(L"Open(strPath, modeRead)", L"Open(path, modeRead)", left, right);
    Check(left.size() == 1 && left[0].begin == 5 && left[0].length == 7, "word left");
    Check(right.size() == 1 && right[0].begin == 5 && right[0].length == 4, "word right");
}

// 모든 묶음을 한쪽으로 복사하면 내용이 같아지고, 전부 되돌리면 처음 바이트로 돌아가야 한다
static void TestCopyAndUndo()
{
    std::mt19937 random(7);
    std::wstring pathA = L"am_test_a.txt";
    std::wstring pathB = L"am_test_b.txt";

    for (int round = 0; round < 300; ++round)
    {
        std::string a;
        std::string b;
        for (int i = 0; i < 20; ++i)
        {
            std::string line = "line " + std::to_string(random() % 30);
            int action = random() % 6;

            if (action != 0)
            {
                a += line;
                a += "\r\n";
            }
            if (action != 1)
            {
                b += line;
                if (action == 2)
                {
                    b += " changed";
                }
                b += "\n";
            }
        }
        if (random() % 2 == 0 && !a.empty())
        {
            a.resize(a.size() - 2);
        }
        if (random() % 2 == 0 && !b.empty())
        {
            b.resize(b.size() - 1);
        }
        WriteBytes(pathA, a);
        WriteBytes(pathB, b);

        CDocument document;
        std::wstring error;
        int badLine = 0;
        document.Open(SIDE_LEFT, pathA, error);
        document.Open(SIDE_RIGHT, pathB, error);

        Side from = SIDE_LEFT;
        if (random() % 2 == 0)
        {
            from = SIDE_RIGHT;
        }
        int guard = 0;
        while (!document.GetHunks().empty() && guard < 100)
        {
            document.CopyHunk(random() % document.GetHunks().size(), from);
            ++guard;
        }
        Check(document.GetHunks().empty(), "copy all");

        const std::vector<TextLine>& left = document.GetFile(SIDE_LEFT).lines;
        const std::vector<TextLine>& right = document.GetFile(SIDE_RIGHT).lines;
        Check(left.size() == right.size(), "copy size");

        while (document.CanUndo())
        {
            document.Undo();
        }
        Check(!document.IsModified(SIDE_LEFT) && !document.IsModified(SIDE_RIGHT), "undo clean");

        std::string bytes;
        document.GetFile(SIDE_LEFT).Encode(bytes, badLine);
        Check(bytes == a, "undo left");
        document.GetFile(SIDE_RIGHT).Encode(bytes, badLine);
        Check(bytes == b, "undo right");
    }

    // 저장이 실제 파일에 반영되고 임시 파일이 남지 않는지 본다
    WriteBytes(pathA, "one\r\ntwo\r\n");
    WriteBytes(pathB, "one\nthree\n");
    CDocument document;
    std::wstring error;
    int badLine = 0;
    document.Open(SIDE_LEFT, pathA, error);
    document.Open(SIDE_RIGHT, pathB, error);
    document.CopyHunk(0, SIDE_LEFT);
    Check(document.IsModified(SIDE_RIGHT), "modified");
    Check(document.Save(SIDE_RIGHT, badLine) == SAVE_OK, "save");
    Check(!document.IsModified(SIDE_RIGHT), "saved clean");
    Check(ReadBytes(pathB) == "one\ntwo\n", "saved bytes");
    Check(GetFileAttributesW((pathB + L".amtmp").c_str()) == INVALID_FILE_ATTRIBUTES, "no temp");
    document.Undo();
    Check(document.IsModified(SIDE_RIGHT), "undo after save");

    DeleteFileW(pathA.c_str());
    DeleteFileW(pathB.c_str());
}

// 같은 줄이 거의 없는 큰 파일에서도 짝을 순서대로 유지하고 끝나는지 본다
static void TestLargeBlock()
{
    std::vector<std::wstring> left;
    std::vector<std::wstring> right;
    CDiffEngine engine;

    for (int i = 0; i < 6000; ++i)
    {
        left.push_back(L"old " + std::to_wstring(i));
        right.push_back(L"new " + std::to_wstring(i));
    }

    DWORD begin = GetTickCount();
    std::vector<DiffRow> rows = engine.Compare(left, right, DiffOptions());
    printf("6000x6000 lines without common line: %lu ms\n", GetTickCount() - begin);
    CheckRows(rows, left.size(), right.size());
    Check(rows.size() == 6000, "large block aligned");
}

// 주석을 무시하면 주석만 적힌 줄의 추가와 삭제도 차이로 세지 않아야 한다
static void TestIgnoredLines()
{
    std::vector<std::wstring> left = { L"int a;", L"// old", L"int b;", L"/* x", L"y */", L"int c;" };
    std::vector<std::wstring> right = { L"int a; // new", L"int b;", L"", L"int c;", L"// tail" };
    DiffOptions options;
    CDiffEngine engine;

    options.ignoreComment = true;
    for (const DiffRow& row : engine.Compare(left, right, options))
    {
        Check(row.kind == ROW_SAME || row.kind == ROW_MINOR, "comment only lines");
    }

    // 코드가 섞인 줄은 그대로 차이로 남아야 한다
    right.push_back(L"int d; // d");
    Check(engine.Compare(left, right, options).back().kind == ROW_ADDED, "code line stays");
}

static void TestFolderCompare()
{
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);

    std::wstring roots[SIDE_COUNT] = { std::wstring(temp) + L"am_left", std::wstring(temp) + L"am_right" };
    for (const std::wstring& root : roots)
    {
        CreateDirectoryW(root.c_str(), nullptr);
        CreateDirectoryW((root + L"\\sub").c_str(), nullptr);
        CreateDirectoryW((root + L"\\Debug").c_str(), nullptr);
        WriteBytes(root + L"\\same.txt", "abc");
        WriteBytes(root + L"\\Debug\\x.txt", "abc");
    }
    WriteBytes(roots[SIDE_LEFT] + L"\\sub\\Edit.txt", "abc");
    WriteBytes(roots[SIDE_RIGHT] + L"\\sub\\edit.txt", "abd");
    WriteBytes(roots[SIDE_LEFT] + L"\\only.txt", "a");

    CFolderCompare compare;
    compare.Start(roots[SIDE_LEFT], roots[SIDE_RIGHT], true, nullptr, WM_NULL);
    while (compare.IsRunning())
    {
        Sleep(5);
    }
    compare.Update();

    const std::vector<FolderEntry>& entries = compare.GetEntries();
    Check(entries.size() == 4, "folder count");
    if (entries.size() == 4)
    {
        Check(entries[0].isFolder && entries[0].state == FOLDER_DIFFERENT, "folder state");
        Check(entries[1].state == FOLDER_DIFFERENT && entries[1].parent == 0, "same size, different content");
        Check(entries[2].state == FOLDER_LEFT_ONLY, "left only");
        Check(entries[3].state == FOLDER_SAME, "same file");
    }
}

int main()
{
    TestRoundTrip();
    TestIgnoredLines();
    TestFolderCompare();
    TestRandomDiff();
    TestAlignment();
    TestOptions();
    TestWords();
    TestCopyAndUndo();
    TestLargeBlock();

    if (g_failed > 0)
    {
        printf("%d failed\n", g_failed);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
