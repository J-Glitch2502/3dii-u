#pragma once
#include <string>
#include <vpad/input.h>
namespace swkbd { struct Request; }
namespace wiiu::network_keyboard {
void request(const std::string &label,const std::string &initial,unsigned limit,bool secret=false,bool numeric=false);
bool request(const swkbd::Request &guest);
void input(const VPADStatus &);  // the GamePad's, its touch calibrated
void buttons(unsigned trigger,unsigned hold);  // the other controllers', as the GamePad's
void no_gamepad();
bool active();  // includes a reply waiting for its owner
bool take(std::string &text,bool &accepted,bool guest=false);
// GPU thread. False if the console has no such keyboard (Cemu): the request is then answered without one. target, if given, readies
// the GamePad's buffer before the keyboard is drawn on it
bool draw(void (*target)()=nullptr);
}
