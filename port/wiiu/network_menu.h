#pragma once
#include <string>
#include <vector>
#include <cstdint>
namespace wiiu::network_menu {
struct Row{std::string label,value;bool enabled=true;};
struct View{std::string title,status;std::vector<Row> rows;int selected=0;float scroll=0;};
enum class Start{Everything,Server,Rooms,Connect,Room};  // Everything: the classic options menu's, with a line for each
void open(Start start);void close();bool active();
bool wireless();void toggle_wireless();std::string status();
void buttons(uint32_t pressed);void pointer(bool down,float x,float y,float right_y,float seconds);
View view();
}
