#pragma once
#include <windows.h>
#include <cwchar>
#include <cstring>

// También sirve si el complemento se detiene antes de crear Runtime.
// No guarda teclas, nombres de jugadores, mensajes de chat ni credenciales.
namespace syncmp {
inline void startupNote(const char* message, bool reset=false) noexcept {
    wchar_t path[MAX_PATH]{};
    const auto n=GetModuleFileNameW(nullptr,path,MAX_PATH);
    if(!n || n>=MAX_PATH)return;
    auto slash=wcsrchr(path,L'\\');
    if(!slash)return;
    slash[1]=0;
    constexpr wchar_t filename[]=L"SyncMP-inicio.log";
    if((slash+1-path)+sizeof(filename)/sizeof(wchar_t)>MAX_PATH)return;
    wcscat_s(path,filename);
    HANDLE out=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,
                           reset?CREATE_ALWAYS:OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(out==INVALID_HANDLE_VALUE)return;
    DWORD written=0;
    WriteFile(out,message,static_cast<DWORD>(strlen(message)),&written,nullptr);
    WriteFile(out,"\r\n",2,&written,nullptr);
    CloseHandle(out);
}
}
