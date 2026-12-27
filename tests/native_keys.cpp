// Exercise the actual SyncMP window subclass without launching or modifying GTA.
#include <windows.h>
#include <cassert>
#include <iostream>
#include <fstream>
#include <vector>
#include "chatlog.hpp"
static HWND testWindow;
static HWND testFocus(){return testWindow;}
#define GetForegroundWindow testFocus
#include "../src/menu.cpp"
#undef GetForegroundWindow

namespace client {
bool typing=false;
bool connected(){return true;}
bool inputOpen(){return typing;}
void cursor(bool){}
}
unsigned int plugin::GetGameVersion(){return 1001;}

struct Event {UINT message; WPARAM key; LPARAM bits;};
static std::vector<Event> received;
static LRESULT CALLBACK gameProc(HWND h,UINT msg,WPARAM key,LPARAM bits){
    if(msg==WM_KEYDOWN || msg==WM_KEYUP || msg==WM_SYSKEYDOWN || msg==WM_SYSKEYUP){
        received.push_back({msg,key,bits});
        return 73;
    }
    return DefWindowProcW(h,msg,key,bits);
}
static void nativeKey(WPARAM key){
    for(const Event& ev:{Event{WM_KEYDOWN,key,1},Event{WM_KEYDOWN,key,0x40000002},
            Event{WM_KEYUP,key,LPARAM(0xc0000001)},Event{WM_SYSKEYDOWN,key,0x20000001},
            Event{WM_SYSKEYUP,key,LPARAM(0xe0000001)}}){
        received.clear();
        assert(SendMessageW(testWindow,ev.message,ev.key,ev.bits)==73);
        assert(received.size()==1 && received[0].message==ev.message &&
               received[0].key==ev.key && received[0].bits==ev.bits);
    }
}
static void menuKey(){
    SendMessageW(testWindow,WM_KEYDOWN,VK_F9,1);
    SendMessageW(testWindow,WM_KEYUP,VK_F9,LPARAM(0xc0000001));
}
static void checkChatLog(){
    namespace fs=std::filesystem;
    using namespace syncmp::chatlog;
    auto root=fs::temp_directory_path()/("syncmp-chat-"+std::to_string(GetCurrentProcessId())+"-"+std::to_string(GetTickCount64()));
    assert(fs::create_directory(root));
    const auto ini=root/"SyncMP.ini";
    std::ofstream(ini)<<"[BetterScreenshots]\nEnabled=true\nDualScreenshots=true\n"
                         "[ChatLogging]\nEnabled=true\nChatlogPath=logs\nChatlogFormat=test\n";
    configure(root,ini);
    line("Prueba de chat: ñ\r\n");
    shutdown();
    {
        std::ifstream in(root/"logs/test.txt",std::ios::binary);
        std::string data((std::istreambuf_iterator<char>(in)),{});
        assert(data.starts_with("\xef\xbb\xbf") && data.ends_with("Prueba de chat: ñ\r\n"));
    }
    assert(WritePrivateProfileStringW(L"ChatLogging",L"Enabled",L"0",ini.c_str()));
    configure(root,ini);
    line("disabled");
    shutdown();
    assert(!fs::exists(root/"logs/test_1.txt"));
    fs::remove_all(root);
}
int main(){
    WNDCLASSW wc{};
    wc.lpfnWndProc=gameProc;
    wc.hInstance=GetModuleHandleW(nullptr);
    wc.lpszClassName=L"SyncMPInputRegression";
    assert(RegisterClassW(&wc));
    testWindow=CreateWindowW(wc.lpszClassName,L"",WS_POPUP,0,0,100,100,nullptr,nullptr,wc.hInstance,nullptr);
    assert(testWindow);
    ui::context=ImGui::CreateContext();
    ui::ready=true;
    ui::window=testWindow;
    assert(SetWindowSubclass(testWindow,ui::proc,0x53594E43,0));
    nativeKey(VK_F8);nativeKey(VK_F7);
    assert(!ui::open());
    menuKey(); assert(ui::open());
    ImGui::GetIO().WantCaptureKeyboard=true;
    nativeKey(VK_F8);nativeKey(VK_F7);
    assert(ui::open());
    menuKey(); assert(!ui::open());
    client::typing=true;
    nativeKey(VK_F8);menuKey();assert(!ui::open());
    RemoveWindowSubclass(testWindow,ui::proc,0x53594E43);
    DestroyWindow(testWindow);
    ImGui::DestroyContext();
    checkChatLog();
    std::cout<<"OK native F8/F7, press/repeat/release, system keys, F9, chat logging\n";
}
