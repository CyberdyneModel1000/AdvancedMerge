// 비교 엔진과 파일 처리의 자동 시험. 화면 없이 콘솔에서 실행한다.
// 실패하면 어떤 항목인지 출력하고 종료 코드 1을 돌려준다.

#include "../src/core/Document.h"
#include "../src/core/FolderCompare.h"
#include "../src/core/MergeEngine.h"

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
        "\xC7\xD1\xB1\xDB\r\n",

        // 글자 중간에서 끊긴 것, 두 인코딩이 섞인 것, 뜻이 없는 바이트
        "\xC7\xD1\xB1\r\n// \xC7\r\nabc\n",
        "\xED\x95\x9C\xEA\xB8\x80 \xED\x95\x9C\xEA\xB8\x80\n\xC7\xD1\n",
        "\xED\x95\x9C\xEA\xB8\x80\r\n\xC7\xD1\xB1\xDB \xC1\xD6\xBC\xAE\r\n",
        "\xE0\x80\x80\xED\xA0\x80\xF0\x9F\x98\x80",
        "\x80\xFF\xFE\x81\x41\xC9\xFE\xFE\xA1",
        std::string("\xFF\xFE" "a\0b", 5)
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

static std::string ReadAll(const std::wstring& path)
{
    CTextFile file;
    std::string bytes;
    int badLine = 0;

    file.Load(path);
    file.Encode(bytes, badLine);
    return bytes;
}

static void WriteAll(const std::wstring& path, const std::string& bytes)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD written = 0;

    WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
    CloseHandle(file);
}

static std::vector<std::wstring> GetTexts(const CTextFile& file)
{
    std::vector<std::wstring> texts;

    for (const TextLine& line : file.lines)
    {
        texts.push_back(line.text);
    }
    return texts;
}

static std::string EncodeSide(const CDocument& document, Side side)
{
    std::string bytes;
    int badLine = 0;

    Check(document.GetFile(side).Encode(bytes, badLine), "encode side");
    return bytes;
}

// 합치기, 되돌리기, 편집, 저장, 다시 열기, 바깥에서 고치기를 마구 섞는다.
// 기록이 파일 내용을 바꾸는 일은 "하나만 되돌리기" 뿐이고, 그때도 그 자리만 바뀌어야 한다.
static void TestMergeLog()
{
    static const char* const words[] = { "{", "}", "break;", "int a;", "int b;", "foo(1);", "return value;", "// \xC7\xD1\xB1\xDB", "", "x += step;" };
    wchar_t temp[MAX_PATH] = {};
    std::mt19937 random(130);
    int reverted = 0;
    int found = 0;
    int kept = 0;

    GetTempPathW(MAX_PATH, temp);
    std::wstring folder = std::wstring(temp) + L"amlogtest";
    std::wstring paths[SIDE_COUNT] = { folder + L"\\l.cpp", folder + L"\\r.cpp" };
    CreateDirectoryW(folder.c_str(), nullptr);
    CMergeLog::SetFolder(folder + L"\\log");
    CMergeLog::Clean(0);

    for (int turn = 0; turn < 250; ++turn)
    {
        CDocument document;
        std::wstring error;
        TextPos caret;
        Side side = SIDE_LEFT;

        for (const std::wstring& path : paths)
        {
            std::string bytes;
            int count = random() % 40;
            for (int i = 0; i < count; ++i)
            {
                bytes += words[random() % 10];
                bytes += "\r\n";
            }
            if (random() % 3 == 0)
            {
                bytes += "last";
            }
            WriteAll(path, bytes);
        }
        CMergeLog::Clean(0);
        document.Open(SIDE_LEFT, paths[SIDE_LEFT], error);
        document.Open(SIDE_RIGHT, paths[SIDE_RIGHT], error);

        for (int step = 0; step < 60; ++step)
        {
            int kind = random() % 16;
            int hunks = static_cast<int>(document.GetHunks().size());
            int rows = static_cast<int>(document.GetRows().size());
            Side pick = static_cast<Side>(random() % SIDE_COUNT);
            int badLine = 0;

            if (kind < 3 && hunks > 0)
            {
                std::string before = EncodeSide(document, SIDE_LEFT) + "|" + EncodeSide(document, SIDE_RIGHT);
                size_t count = document.GetMergeItems().size();
                document.CopyHunk(random() % hunks, pick, random() % 5 == 0);

                // 방금 합친 것을 되돌리면 바이트까지 처음과 같아야 한다
                std::vector<MergeItem> items = document.GetMergeItems();
                if (items.size() > count && random() % 2 == 0)
                {
                    Check(document.RevertMerge(items.back().record.id), "revert at once");
                    Check(EncodeSide(document, SIDE_LEFT) + "|" + EncodeSide(document, SIDE_RIGHT) == before, "revert at once bytes");
                    Check(document.GetMergeItems().size() <= count, "revert drops item");
                }
            }
            else if (kind == 3 && rows > 0)
            {
                int begin = random() % rows;
                document.CopyRows(begin, begin + 1 + random() % 3, pick);
            }
            else if (kind == 4)
            {
                document.CopyAll(pick, false);
            }
            else if (kind == 5 || kind == 6)
            {
                document.Undo(side, caret);
            }
            else if (kind == 7)
            {
                document.Redo(side, caret);
            }
            else if (kind < 11)
            {
                int lines = static_cast<int>(document.GetFile(pick).lines.size());
                TextPos begin;
                TextPos end;
                begin.line = random() % (lines + 1);
                begin.column = random() % 6;
                end = begin;
                if (random() % 3 == 0)
                {
                    end.line += random() % 3;
                    end.column = random() % 6;
                }
                static const wchar_t* const texts[] = { L"z", L"\r\n", L"new\r\nline\r\n", L"" };
                begin = document.LimitPosition(pick, begin);
                end = document.LimitPosition(pick, end);
                if (end.line > begin.line || end.column >= begin.column)
                {
                    document.EditText(pick, begin, end, texts[random() % 4], random() % 2 == 0);
                }
            }
            else if (kind == 11)
            {
                Check(document.Save(pick, badLine) == SAVE_OK, "log save");
                Check(ReadAll(document.GetFile(pick).GetPath()) == EncodeSide(document, pick), "log save bytes");
            }
            else if (kind == 12)
            {
                // 둘 다 저장하고 다시 읽는다. 찾은 기록은 반드시 저장할 때와 같은 자리여야 한다.
                document.Save(SIDE_LEFT, badLine);
                document.Save(SIDE_RIGHT, badLine);
                std::vector<MergeItem> before = document.GetMergeItems();
                std::string bytes = EncodeSide(document, SIDE_LEFT) + "|" + EncodeSide(document, SIDE_RIGHT);
                Check(document.Reload(error), "log reload");
                Check(EncodeSide(document, SIDE_LEFT) + "|" + EncodeSide(document, SIDE_RIGHT) == bytes, "log reload bytes");
                std::vector<MergeItem> after = document.GetMergeItems();
                Check(before.size() == after.size(), "log reload count");
                for (const MergeItem& item : after)
                {
                    for (const MergeItem& old : before)
                    {
                        bool same = old.side == item.side && old.record.after == item.record.after && old.record.line == item.record.line && old.record.above == item.record.above;
                        if (same && item.state == MERGE_STATE_KEPT && old.begin >= 0)
                        {
                            ++found;
                            Check(item.begin == item.record.line, "log located line");
                        }
                    }
                }
            }
            else if (kind == 13)
            {
                // 다른 프로그램이 앞뒤에 줄을 더 넣었다
                std::string bytes = ReadAll(document.GetFile(pick).GetPath());
                WriteAll(document.GetFile(pick).GetPath(), "// outside\r\n" + bytes);
                document.Reload(error);
                Check(EncodeSide(document, pick) == "// outside\r\n" + bytes, "outside bytes");
            }
            else if (kind == 14)
            {
                document.SwapSides();
            }
            else
            {
                std::vector<MergeItem> items = document.GetMergeItems();
                if (!items.empty())
                {
                    MergeItem item = items[random() % items.size()];
                    std::vector<std::wstring> expected = GetTexts(document.GetFile(item.side));
                    std::string bytes = EncodeSide(document, item.side);
                    bool ok = document.RevertMerge(item.record.id);
                    Check(ok == (item.state == MERGE_STATE_KEPT), "revert only kept");
                    if (ok)
                    {
                        ++reverted;
                        expected.erase(expected.begin() + item.begin, expected.begin() + item.end);
                        for (size_t i = 0; i < item.record.before.size(); ++i)
                        {
                            expected.insert(expected.begin() + item.begin + i, item.record.before[i].text);
                        }
                        Check(GetTexts(document.GetFile(item.side)) == expected, "revert only there");
                        if (random() % 2 == 0)
                        {
                            document.Undo(side, caret);
                            Check(EncodeSide(document, item.side) == bytes, "undo revert");
                        }
                    }
                    else
                    {
                        Check(EncodeSide(document, item.side) == bytes, "refused revert");
                    }
                }
            }

            for (const MergeItem& item : document.GetMergeItems())
            {
                if (item.state != MERGE_STATE_KEPT)
                {
                    continue;
                }
                ++kept;
                std::vector<std::wstring> texts = GetTexts(document.GetFile(item.side));
                Check(std::vector<std::wstring>(texts.begin() + item.begin, texts.begin() + item.end) == item.record.after, "kept text");
            }
        }

        // 저장한 뒤 모두 확인하면 남는 것이 없다
        int badLine = 0;
        document.Save(SIDE_LEFT, badLine);
        document.Save(SIDE_RIGHT, badLine);
        document.ConfirmAllMerges();
        Check(document.GetMergeItems().empty(), "confirm all");
        document.Reload(error);
        Check(document.GetMergeItems().empty(), "confirm all saved");
    }
    printf("merge log: kept %d, reverted %d, found again %d\n", kept, reverted, found);
    Check(reverted > 100 && found > 100, "merge log coverage");
    CMergeLog::Clean(0);
    CMergeLog::SetFolder(std::wstring());
}

static std::string EncodeFile(const CTextFile& file)
{
    std::string bytes;
    int badLine = 0;

    Check(file.Encode(bytes, badLine), "encode file");
    return bytes;
}

// 한글 주석이 깨지던 상황들. 어떤 경우에도 고치지 않은 줄의 바이트는 그대로여야 한다.
static void TestKoreanSafety()
{
    const std::string korean949 = "// \xC7\xD1\xB1\xDB\r\n";
    const std::string korean8 = "// \xED\x95\x9C\xEA\xB8\x80\r\n";
    std::mt19937 random(949);
    std::string bytes;
    int badLine = 0;

    // 영문만 있던 파일에 CP949 파일의 한글을 복사하면 CP949 로 저장된다
    CTextFile plain;
    CTextFile other;
    plain.Parse("int a;\r\n");
    other.Parse(korean949);
    Check(plain.GetEncodingName() == L"ASCII", "plain name");
    plain.lines.push_back(other.lines[0]);
    plain.ResolveEncoding(other);
    Check(EncodeFile(plain) == "int a;\r\n" + korean949, "copy to plain 949");

    // 반대쪽이 UTF-8(BOM) 이면 그것을 따른다
    plain.Parse("int a;\r\n");
    other.Parse("\xEF\xBB\xBF" + korean8);
    plain.lines.push_back(other.lines[0]);
    plain.ResolveEncoding(other);
    Check(EncodeFile(plain) == "\xEF\xBB\xBFint a;\r\n" + korean8, "copy to plain utf8 bom");

    // 둘 다 영문이면 한글은 CP949, CP949 에 없는 글자가 있으면 BOM 있는 UTF-8
    plain.SetMemory(L"a.cpp", "int a;\n");
    other.SetMemory(L"a.cpp", "int a;\n");
    plain.lines[0].text = L"\xD55C\xAE00";
    plain.ResolveEncoding(other);
    Check(EncodeFile(plain) == "\xC7\xD1\xB1\xDB\n", "typed korean");
    plain.SetMemory(L"a.cpp", "int a;\n");
    plain.lines[0].text = L"\x0E01";
    plain.ResolveEncoding(other);
    Check(EncodeFile(plain).compare(0, 3, "\xEF\xBB\xBF") == 0, "typed thai");
    plain.SetMemory(L"a.json", "{}\n");
    plain.lines[0].text = L"\xD55C";
    plain.ResolveEncoding(other);
    Check(EncodeFile(plain) == "\xED\x95\x9C\n", "json korean");

    // 이미 한글이 있던 파일은 반대쪽이 무엇이든 제 인코딩을 지킨다
    plain.Parse(korean8);
    other.Parse(korean949);
    plain.ResolveEncoding(other);
    plain.lines.push_back(other.lines[0]);
    Check(EncodeFile(plain) == korean8 + korean8, "keep utf8");

    // 뜻을 모르는 바이트를 다른 파일로 옮기는 것은 막는다
    other.Parse("\xC7\xD1 \xC7\r\n");
    Check(other.GetEscapeCount() == 1, "escape count");
    plain.Parse(korean8);
    plain.lines.push_back(other.lines[0]);
    Check(!plain.Encode(bytes, badLine) && badLine == 1, "foreign escape");

    // 아무 바이트나 섞은 파일도 한 줄만 고치면 나머지는 그대로 남는다
    for (int turn = 0; turn < 3000; ++turn)
    {
        std::string first;
        std::string last;
        for (int i = 0; i < 40; ++i)
        {
            for (std::string* part : { &first, &last })
            {
                int kind = random() % 6;
                if (kind == 0)
                {
                    part->push_back(static_cast<char>(random() % 256));
                }
                else if (kind < 3)
                {
                    *part += "\xC7\xD1\xB1\xDB";
                }
                else if (kind == 3)
                {
                    *part += "\xED\x95\x9C";
                }
                else
                {
                    *part += "x ";
                }
            }
        }

        CTextFile file;
        file.Parse(first + "\nEDIT\n" + last);
        Check(EncodeFile(file) == first + "\nEDIT\n" + last, "random round trip");
        for (TextLine& line : file.lines)
        {
            if (line.text == L"EDIT")
            {
                line.text = L"changed";
            }
        }
        if (file.GetEncodingName().compare(0, 6, L"UTF-16") != 0)
        {
            Check(EncodeFile(file) == first + "\nchanged\n" + last, "random edit");
        }
    }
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
    Side side = SIDE_LEFT;
    TextPos caret;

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
            document.Undo(side, caret);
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
    document.Undo(side, caret);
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
    compare.Start(roots[SIDE_LEFT], roots[SIDE_RIGHT], true, nullptr, WM_NULL, 0);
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

static void OpenText(CDocument& document, const std::string& left, const std::string& right)
{
    document.OpenMemory(SIDE_LEFT, L"a.cpp", left);
    document.OpenMemory(SIDE_RIGHT, L"b.cpp", right);
}

static std::string GetBytes(const CDocument& document, Side side)
{
    std::string bytes;
    int badLine = 0;

    document.GetFile(side).Encode(bytes, badLine);
    return bytes;
}

static void TestEdit()
{
    CDocument document;
    Side side = SIDE_LEFT;
    TextPos caret;

    OpenText(document, "one\r\ntwo\r\n", "one\r\ntwo\r\n");
    caret = document.EditText(SIDE_LEFT, { 0, 3 }, { 0, 3 }, L"x", true);
    caret = document.EditText(SIDE_LEFT, caret, caret, L"y", true);
    Check(GetBytes(document, SIDE_LEFT) == "onexy\r\ntwo\r\n", "typing");
    Check(document.GetRows()[0].kind == ROW_MODIFIED && document.NeedsCompare(), "quick row");
    document.CompareNow();
    Check(document.GetDiffCount() == 1, "typing compare");
    document.Undo(side, caret);
    Check(GetBytes(document, SIDE_LEFT) == "one\r\ntwo\r\n" && !document.IsModified(SIDE_LEFT), "typing undone at once");
    document.Redo(side, caret);
    Check(GetBytes(document, SIDE_LEFT) == "onexy\r\ntwo\r\n", "typing redo");
    document.Undo(side, caret);

    // 줄을 나누고 합치고, 여러 줄을 붙여 넣는다
    caret = document.EditText(SIDE_LEFT, { 1, 1 }, { 1, 1 }, L"\r\n", false);
    Check(GetBytes(document, SIDE_LEFT) == "one\r\nt\r\nwo\r\n" && caret.line == 2 && caret.column == 0, "split line");
    document.EditText(SIDE_LEFT, { 0, 1 }, { 2, 1 }, L"A\nB", false);
    Check(GetBytes(document, SIDE_LEFT) == "oA\r\nBo\r\n", "paste over lines");
    Check(document.GetText(SIDE_LEFT, { 0, 1 }, { 1, 1 }) == L"A\r\nB", "get text");

    // 빈 파일에 쓰기 시작하기
    OpenText(document, "", "x");
    document.EditText(SIDE_LEFT, { 0, 0 }, { 0, 0 }, L"x", true);
    document.CompareNow();
    Check(GetBytes(document, SIDE_LEFT) == "x" && document.GetHunks().empty(), "edit empty file");

    // 무작위로 고친 뒤 모두 되돌리면 처음과 같아야 한다
    std::mt19937 random(7);
    std::string original = "a\r\nbb\r\nccc\r\nd";
    OpenText(document, original, "a\r\nccc\r\n");
    for (int i = 0; i < 500; ++i)
    {
        Side target = static_cast<Side>(random() % 2);
        const std::vector<TextLine>& lines = document.GetFile(target).lines;
        TextPos begin;
        if (!lines.empty())
        {
            begin.line = random() % lines.size();
            begin.column = random() % (lines[begin.line].text.size() + 1);
        }
        TextPos end = begin;
        if (!lines.empty() && random() % 2 == 0)
        {
            end.line = begin.line + random() % (lines.size() - begin.line);
            end.column = static_cast<int>(lines[end.line].text.size());
        }
        const wchar_t* const texts[] = { L"q", L"\n", L"", L"r\ns" };
        document.EditText(target, begin, end, texts[random() % 4], random() % 2 == 0);
        if (random() % 5 == 0)
        {
            document.CopyAll(target, false);
            Check(document.GetHunks().empty(), "copy all");
        }
    }
    while (document.CanUndo())
    {
        document.Undo(side, caret);
    }
    Check(GetBytes(document, SIDE_LEFT) == original && GetBytes(document, SIDE_RIGHT) == "a\r\nccc\r\n", "undo everything");
    Check(!document.IsModified(SIDE_LEFT) && !document.IsModified(SIDE_RIGHT), "undo clears modified");
}

static void TestFind()
{
    CDocument document;
    FindOptions options;

    OpenText(document, "Foo foo\nfoobar\n", "none\n");
    Check(document.Find(L"foo", options).size() == 3, "find ignore case");
    options.matchCase = true;
    options.wholeWord = true;
    Check(document.Find(L"foo", options).size() == 1, "find whole word");
    options = FindOptions();
    options.useRegex = true;
    Check(document.Find(L"fo+b", options).size() == 1 && document.Find(L"(", options).empty(), "find regex");
    Check(document.ReplaceAll(SIDE_LEFT, L"(o+)", L"<$1>", options) == 3, "replace count");
    Check(GetBytes(document, SIDE_LEFT) == "F<oo> f<oo>\nf<oo>bar\n", "replace text");
}

static void TestMovesAndPins()
{
    CDocument document;
    OpenText(document, "void A()\n{\n  one();\n}\nstep1();\nstep2();\nstep3();\nstep4();\nstep5();\n", "step1();\nstep2();\nstep3();\nstep4();\nstep5();\nvoid A()\n{\n  one();\n}\n");
    int moved = 0;
    for (const DiffRow& row : document.GetRows())
    {
        if (row.moved >= 0)
        {
            ++moved;
        }
    }
    Check(moved == 8, "moved block");

    OpenText(document, "alpha\nbeta\n", "gamma\ndelta\n");
    document.TogglePin(0, 1);
    Check(document.GetRowOfLine(SIDE_LEFT, 0) == document.GetRowOfLine(SIDE_RIGHT, 1), "pin");
    document.TogglePin(0, 1);
    Check(document.GetRowOfLine(SIDE_LEFT, 0) != document.GetRowOfLine(SIDE_RIGHT, 1), "unpin");

    DiffOptions options;
    options.ignorePatterns.push_back(L"\\d+");
    document.SetOptions(options);
    OpenText(document, "build 12\n", "build 345\n");
    Check(document.GetDiffCount() == 0, "ignore pattern");
}

static void TestMerge()
{
    wchar_t temp[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, temp);
    std::wstring folder = temp;
    CMergeEngine merge;
    std::wstring error;
    int badLine = 0;

    WriteBytes(folder + L"base.txt", "1\n2\n3\n4\n5\n6\n7\n");
    WriteBytes(folder + L"left.txt", "1\n2L\n3\n4\n5L\n6\n7\n");
    WriteBytes(folder + L"right.txt", "1\n2\n3\n4\n5R\n6\n7\n8\n");
    Check(merge.Open(folder + L"left.txt", folder + L"base.txt", folder + L"right.txt", error), "merge open");
    Check(merge.GetConflicts() == 1 && merge.GetOpenConflicts() == 1, "merge conflict count");
    for (size_t i = 0; i < merge.GetChunks().size(); ++i)
    {
        if (merge.GetChunks()[i].kind == MERGE_CONFLICT)
        {
            merge.SetChoice(static_cast<int>(i), CHOICE_RIGHT_LEFT);
        }
    }
    Check(merge.Save(folder + L"out.txt", badLine) == SAVE_OK, "merge save");
    Check(ReadBytes(folder + L"out.txt") == "1\n2L\n3\n4\n5R\n5L\n6\n7\n8\n", "merge result");
}

static void TestRenames()
{
    CDiffEngine engine;
    DiffOptions options;
    std::vector<std::wstring> left = { L"int nCount = 0;", L"nCountMax = nCount + 1;" };
    std::vector<std::wstring> right = { L"int m_count = 0;", L"nCountMax = m_count + 1;" };

    Check(engine.Compare(left, right, options)[0].kind == ROW_MODIFIED, "rename off");
    options.renames.push_back({ L"nCount", L"m_count" });
    std::vector<DiffRow> rows = engine.Compare(left, right, options);
    Check(rows.size() == 2 && rows[0].kind == ROW_MINOR && rows[1].kind == ROW_MINOR, "rename on");

    // 이름의 일부만 같은 것은 바꾸지 않는다
    options.renames[0].from = L"Count";
    Check(engine.Compare(left, right, options)[0].kind == ROW_MODIFIED, "rename whole name");
}

static void TestAppendCopy()
{
    CDocument document;

    document.OpenMemory(SIDE_LEFT, L"a", "1\nL\n3\n");
    document.OpenMemory(SIDE_RIGHT, L"b", "1\nR\n3\n");
    document.CopyHunk(0, SIDE_LEFT, true);

    const std::vector<TextLine>& lines = document.GetFile(SIDE_RIGHT).lines;
    Check(lines.size() == 4 && lines[1].text == L"R" && lines[2].text == L"L" && lines[3].text == L"3", "append copy");
}

// 줄이 빠지거나 겹치지 않고, 줄 번호와 행이 서로 맞는지
static bool IsSound(const CDocument& document)
{
    for (int i = SIDE_LEFT; i < SIDE_COUNT; ++i)
    {
        Side side = static_cast<Side>(i);
        int next = 0;
        const std::vector<DiffRow>& rows = document.GetRows();

        for (size_t k = 0; k < rows.size(); ++k)
        {
            if (rows[k].line[side] < 0)
            {
                continue;
            }
            if (rows[k].line[side] != next || document.GetRowOfLine(side, next) != static_cast<int>(k))
            {
                return false;
            }
            ++next;
        }
        if (next != static_cast<int>(document.GetFile(side).lines.size()))
        {
            return false;
        }
    }
    return true;
}

// 큰 파일에서는 고친 줄만 먼저 반영하고 전체 비교를 미룬다. 미룬 동안에도 행이 어긋나지 않아야 한다.
static void TestDeferredCompare()
{
    CDocument document;
    std::string left;
    std::string right;
    bool sound = true;
    bool wasStale = false;

    srand(7);
    for (int i = 0; i < 40000; ++i)
    {
        std::string line = "value" + std::to_string(rand() % 9000) + " = call" + std::to_string(rand() % 9000) + "(a, b);\n";
        left += line;
        if (rand() % 20 == 0)
        {
            line = "changed" + line;
        }
        if (rand() % 40 != 0)
        {
            right += line;
        }
    }
    document.OpenMemory(SIDE_LEFT, L"a", left);
    document.OpenMemory(SIDE_RIGHT, L"b", right);

    static const wchar_t* const texts[] = { L"x", L"\n", L"a\nb\nc", L"", L"one\n" };
    for (int i = 0; i < 200; ++i)
    {
        Side side = static_cast<Side>(rand() % SIDE_COUNT);
        int count = static_cast<int>(document.GetFile(side).lines.size());
        TextPos begin;
        TextPos end;
        begin.line = rand() % (count - 5);
        end.line = begin.line + rand() % 4;
        if (rand() % 4 == 0)
        {
            TextPos caret;
            document.Undo(side, caret);
        }
        else
        {
            document.EditText(side, begin, end, texts[rand() % 5], false);
        }
        wasStale = wasStale || document.NeedsCompare();
        sound = sound && IsSound(document);
    }
    Check(sound, "deferred rows");
    Check(wasStale, "deferred used");

    // 미룬 비교를 마친 결과는 처음부터 비교한 것과 같아야 한다
    document.CompareNow();
    std::vector<DiffRow> rows = document.GetRows();
    document.SetOptions(document.GetOptions());
    bool same = rows.size() == document.GetRows().size();
    for (size_t i = 0; same && i < rows.size(); ++i)
    {
        const DiffRow& row = document.GetRows()[i];
        same = rows[i].kind == row.kind && rows[i].line[SIDE_LEFT] == row.line[SIDE_LEFT] && rows[i].line[SIDE_RIGHT] == row.line[SIDE_RIGHT];
    }
    Check(same, "deferred result");

    // 비교하는 동안 내용이 바뀌면 그 결과는 버려야 한다
    document.EditText(SIDE_LEFT, TextPos(), TextPos(), L"q", true);
    std::shared_ptr<CompareJob> job = document.BeginCompare();
    CDocument::RunCompare(*job);
    document.EditText(SIDE_LEFT, TextPos(), TextPos(), L"q", true);
    Check(!document.FinishCompare(*job) && document.NeedsCompare(), "outdated result");
}

// 내용이 짧아진 뒤 예전 자리를 넘겨도 범위를 벗어나지 않아야 한다
static void TestOutdatedPosition()
{
    CDocument document;
    TextPos outside;

    outside.line = 9;
    outside.column = 40;
    document.OpenMemory(SIDE_LEFT, L"a", "");
    document.OpenMemory(SIDE_RIGHT, L"b", "abc\n");

    TextPos empty = document.LimitPosition(SIDE_LEFT, outside);
    TextPos last = document.LimitPosition(SIDE_RIGHT, outside);
    Check(empty.line == 0 && empty.column == 0, "limit empty");
    Check(last.line == 0 && last.column == 3, "limit end");

    document.EditText(SIDE_LEFT, outside, outside, L"x", true);
    document.EditText(SIDE_RIGHT, outside, outside, L"d", true);
    Check(document.GetFile(SIDE_LEFT).lines[0].text == L"x" && document.GetFile(SIDE_RIGHT).lines[0].text == L"abcd", "edit outdated");
}

// 정규식은 긴 줄에서 스택이 넘쳐 프로그램이 꺼진 적이 있다. 긴 줄은 건너뛰고 나머지는 평소처럼 해야 한다.
static void TestLongLineRegex()
{
    CDocument document;
    DiffOptions diff;
    FindOptions find;
    std::string longLine(300000, 'a');

    diff.ignorePatterns.push_back(L"(a|b)*c");
    document.SetOptions(diff);
    document.OpenMemory(SIDE_LEFT, L"a", longLine + "\nabc 1\n");
    document.OpenMemory(SIDE_RIGHT, L"b", longLine + "\nbac 1\n");
    Check(document.GetDiffCount() == 0, "long line ignore");

    find.useRegex = true;
    Check(document.Find(L"(a|b)+", find).size() == 2, "long line find");
    Check(document.ReplaceAll(SIDE_LEFT, L"(a|b)+", L"x", find) == 1, "long line replace");
    Check(document.GetFile(SIDE_LEFT).lines[0].text.size() == longLine.size() && document.GetFile(SIDE_LEFT).lines[1].text == L"xc 1", "long line kept");
}

// 한쪽을 읽지 못하면 다른 쪽도 바꾸지 않아야 한다. 한쪽만 짧아지면 비교 결과가 없는 줄을 가리켜 프로그램이 꺼진다.
static void TestReloadFailure()
{
    wchar_t folder[MAX_PATH] = {};
    CDocument document;
    std::wstring error;

    GetTempPathW(MAX_PATH, folder);
    std::wstring left = std::wstring(folder) + L"am_reload_a.txt";
    std::wstring right = std::wstring(folder) + L"am_reload_b.txt";
    WriteBytes(left, "1\n2\n3\n4\n5\n");
    WriteBytes(right, "1\n2\n3\n4\n6\n");
    document.Open(SIDE_LEFT, left, error);
    document.Open(SIDE_RIGHT, right, error);
    size_t rowCount = document.GetRows().size();

    WriteBytes(left, "1\n");
    HANDLE lock = CreateFileW(right.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    Check(!document.Reload(error), "reload locked");
    Check(document.GetFile(SIDE_LEFT).lines.size() == 5 && document.GetRows().size() == rowCount, "reload keeps both");
    Check(document.GetFile(SIDE_LEFT).IsChangedOnDisk(), "reload asks again");
    CloseHandle(lock);

    Check(document.Reload(error) && document.GetFile(SIDE_LEFT).lines.size() == 1 && document.GetRows().size() == 5, "reload after unlock");
    DeleteFileW(left.c_str());
    DeleteFileW(right.c_str());
}

int main()
{
    TestRoundTrip();
    TestIgnoredLines();
    TestFolderCompare();
    TestEdit();
    TestFind();
    TestMovesAndPins();
    TestMerge();
    TestRenames();
    TestAppendCopy();
    TestDeferredCompare();
    TestOutdatedPosition();
    TestKoreanSafety();
    TestMergeLog();
    TestRandomDiff();
    TestAlignment();
    TestOptions();
    TestWords();
    TestCopyAndUndo();
    TestLargeBlock();
    TestLongLineRegex();
    TestReloadFailure();

    if (g_failed > 0)
    {
        printf("%d failed\n", g_failed);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
