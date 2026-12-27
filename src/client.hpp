#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include <array>
namespace client {
struct Person {void* ped=nullptr; std::string nick; int skin=-1,id=-1; bool local=false;};
struct Vehicle {std::string plate; uintptr_t identity=0; int id=-1;};
struct Model {int id=0,base=-1,refs=0,txd=-1,kind=-1;unsigned dffCrc=0,txdCrc=0;bool loaded=false;};
std::vector<Model> models();
bool details(Model&);
bool preload(int);
void hideChat(bool hide);
using Cmd=void(__cdecl*)(const char*);
const char* version();
bool connected();
bool playing();
bool inputOpen();
void cursor(bool show);
void chat(const std::string& msg,bool welcome=false);
bool command(const char* name,Cmd callback);
std::string server();
Person person(void* ped);
std::vector<Person> players();
using Attachments=std::array<void*,10>;
Attachments attachments(int id,void* ped,bool local);
Vehicle vehicle(void* car);
}
