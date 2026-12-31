// 무엇을 합쳤는지 남기는 기록.
//
// 기록은 소스 파일과 완전히 따로 있는 메모다. 기록이 틀리거나 사라져도 소스 파일은 영향을 받지 않는다.
// 줄 번호는 참고만 하고, 넣었던 내용과 앞뒤 줄을 견주어 지금 자리를 찾는다. 확실하지 않으면 찾지 못한 것으로 둔다.

#pragma once

#include "TextFile.h"

#include <string>
#include <vector>

struct MergeRecord
{
    // 문서 안에서만 쓰는 번호. 줄(TextLine)의 mark 와 cut 이 이 번호를 가리킨다.
    int id = 0;
    std::wstring time;

    // 복사해 온 파일과, 화면에서 왼쪽에서 오른쪽으로 옮겼는지
    std::wstring from;
    bool toRight = true;

    // 합치기 전에 그 자리에 있던 줄과, 넣은 줄
    std::vector<TextLine> before;
    std::vector<std::wstring> after;

    // 마지막으로 저장했을 때 그 자리에 있던 내용. 합친 뒤에 손으로 고쳤으면 after 와 다르다.
    std::vector<std::wstring> now;
    std::vector<std::wstring> above;
    std::vector<std::wstring> below;
    int line = 0;

    // 파일의 맨 끝을 바꾼 경우, 바꾸기 전에 파일이 줄바꿈으로 끝났는지
    bool endingBefore = true;
};

class CMergeLog
{
public:
    // 기록을 둘 폴더. 정하지 않으면 아무것도 저장하지 않는다.
    static void SetFolder(const std::wstring& folder);

    static std::vector<MergeRecord> Load(const std::wstring& path);

    // 기록이 하나도 없으면 파일을 지운다
    static void Save(const std::wstring& path, const std::vector<MergeRecord>& records);

    // 저장해 둔 기록 가운데 이것과 같은 하나를 지운다
    static void Remove(const std::wstring& path, const MergeRecord& record);

    // 오래된 기록을 지운다. days 가 0 이면 모두 지운다.
    static void Clean(int days);

    // 첫 기록이 생기기 직전의 파일을 그대로 남겨 둔다. 이미 기록이 있으면 아무 일도 하지 않는다.
    static void KeepBase(const std::wstring& path);
    static bool ReadBase(const std::wstring& path, std::string& bytes);

    // now(지운 기록이면 앞뒤 줄)가 놓인 자리를 찾는다. 하나로 정할 수 없으면 -1
    static int Locate(const MergeRecord& record, const std::vector<TextLine>& lines);

    // 앞뒤 몇 줄을 적어 둔다. begin 과 end 는 넣은 자리의 범위
    static void Remember(MergeRecord& record, const std::vector<TextLine>& lines, int begin, int end);

private:
    static std::wstring GetPath(const std::wstring& path, const wchar_t* extension);
};
