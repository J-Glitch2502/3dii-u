#pragma once
#include <string>
#include <vpad/input.h>
namespace swkbd { struct Request; }
namespace wiiu::network_keyboard {
void request(const std::string &label,const std::string &initial,unsigned limit,bool secret=false,bool numeric=false);
bool request(const swkbd::Request &guest);
void input(const VPADStatus &);  // its touch calibrated
void controllers(unsigned hold,unsigned trigger);  // every other controller's buttons, as VPAD_BUTTON_*
bool active();  // includes a reply waiting for its owner
bool take(std::string &text,bool &accepted,bool guest=false);
// GPU thread; tries the native keyboard, false if unavailable. target, if given, readies the TV's (true) or the GamePad's (false)
// buffer before the keyboard is drawn on it (else both go on the bound one)
bool draw(void (*target)(bool tv)=nullptr);
bool fallback_pending();
void fallback_finish(const std::string &,bool);
std::string label();
std::string initial();
unsigned limit();
bool secret();
bool numeric();
}
