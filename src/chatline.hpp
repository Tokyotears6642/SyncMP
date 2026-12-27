#pragma once
#include <windows.h>
#include <algorithm>
#include <string>
#include "version.h"

namespace syncmp {
// Source and UI strings are UTF-8. The Spanish SA-MP client uses single-byte text.
inline std::string chatLine(const std::string& text,bool welcome=false) {
    constexpr size_t maxLine=144;
    std::string line=welcome ? "{69C2FF}[SYNCMP versi\xF3n " SYNCMP_VERSION "]{FFBAA1} "
                             : "{69C2FF}[SYNCMP]{FFBAA1} ";
    const auto room=maxLine-line.size();
    if(text.empty())return line;
    const auto n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.c_str(),-1,nullptr,0);
    if(n<=0)return line+text.substr(0,room); // Already in the client's code page.
    std::wstring wide(n,L'\0');
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text.c_str(),-1,wide.data(),n);
    char body[maxLine]{};
    int count=WideCharToMultiByte(1252,0,wide.data(),(std::min)(n-1,int(room)),body,int(room),nullptr,nullptr);
    return line.append(body,count);
}
}
