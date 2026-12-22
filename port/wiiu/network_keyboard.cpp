#include "network_keyboard.h"
#include "wiiu.h"
#include "rt.h"
#include "swkbd.h"
#include <nn/swkbd.h>
#include <coreinit/filesystem.h>
#include <coreinit/dynload.h>
#include <gx2/event.h>
#include <malloc.h>
#include <mutex>
#include <optional>
#include <algorithm>
#include <cstring>
namespace kernel { int cfg_language(); }
namespace wiiu::network_keyboard {
namespace {
std::mutex mutex;
bool requested,opened,finished,ok,native_created;
std::string heading,text,original;
unsigned maximum=128;
bool password,numpad;
std::optional<swkbd::Request> guest_request;
VPADStatus pad{};
unsigned other_hold;  // held on the other controllers
void *memory;
FSClient *client;
bool drawn;  // its first picture has been made
bool can_state,can_mute;  // what this swkbd.rpl has: Cemu's own lacks some
unsigned closing;  // frames since the player was done, while the keyboard goes away
constexpr unsigned CLOSE_LEAST=15,CLOSE_MOST=120;
char16_t initial_text[513]{};
void release_native() {
    // Destroy unloads swkbd.rpl and its memory goes back to the heap, so nothing may still draw or play from them
    if(native_created){GX2DrawDone();nn::swkbd::Destroy();}
    native_created=false;closing=0;
    if(client){FSDelClient(client,FS_ERROR_FLAG_NONE);free(client);client=nullptr;}
    free(memory);memory=nullptr;
}
// Without the Wii U's keyboard the game goes on with a text it will take, and the network menu keeps what it had.
void step(const char *what){LOG("[keyboard] %s\n",what);wiiu::log_soon=true;}  // on the card, should the next one never end
bool unavailable(const char *why) {
    wiiu::log_soon=true;
    release_native();
    // a text of ours the game has refused already would be refused again, forever
    ok=guest_request.has_value()&&!(guest_request->refused&&guest_request->can_cancel);
    text=ok?swkbd::stand_in(*guest_request):std::string{};
    LOG("[keyboard] %s: %s\n",why,ok?"the game gets a text of its own":"cancelled");
    opened=false;finished=true;
    return false;
}
// The Wii U's keyboard for a language, which goes with the region it was sold in
nn::swkbd::RegionType region_of(int language) {
    using R=nn::swkbd::RegionType;
    switch(language){
    case 0:return R::Japan;
    case 3:case 4:case 8:case 10:return R::Europe;
    case 6:return R::China;
    case 7:return R::Korea;
    case 11:return R::Taiwan;
    default:return R::USA;
    }
}
}
namespace {
// UTF-8 to UTF-16 units, at most `limit` of them (a pair is never split)
void widen(const std::string &in,char16_t *out,unsigned limit) {
    unsigned n=0;
    for(size_t i=0;i<in.size();){
        const unsigned char c=in[i];
        const int len=c<0x80?1:(c>>5)==6?2:(c>>4)==14?3:(c>>3)==30?4:1;
        unsigned cp=len==1?c:len==2?c&0x1f:len==3?c&0x0f:c&0x07;
        for(int k=1;k<len&&i+k<in.size();k++)cp=cp<<6|((unsigned char)in[i+k]&0x3f);
        i+=len;
        if(cp>=0x10000){if(n+2>limit)break;cp-=0x10000;out[n++]=char16_t(0xd800|cp>>10);out[n++]=char16_t(0xdc00|(cp&0x3ff));}
        else{if(n+1>limit)break;out[n++]=char16_t(cp);}
    }
}
// UTF-16 to UTF-8, control characters left out
std::string narrow(const char16_t *p,unsigned limit) {
    std::string s;
    for(unsigned i=0;p&&i<limit&&p[i];i++){
        unsigned cp=p[i];
        if(cp>=0xd800&&cp<0xdc00&&i+1<limit&&p[i+1]>=0xdc00&&p[i+1]<0xe000)cp=0x10000+((cp-0xd800)<<10)+(p[++i]-0xdc00);
        if(cp<32||cp==127)continue;
        if(cp<0x80)s+=char(cp);
        else if(cp<0x800){s+=char(0xc0|cp>>6);s+=char(0x80|(cp&0x3f));}
        else if(cp<0x10000){s+=char(0xe0|cp>>12);s+=char(0x80|(cp>>6&0x3f));s+=char(0x80|(cp&0x3f));}
        else{s+=char(0xf0|cp>>18);s+=char(0x80|(cp>>12&0x3f));s+=char(0x80|(cp>>6&0x3f));s+=char(0x80|(cp&0x3f));}
    }
    return s;
}
}
static bool queue(const std::string &title,const std::string &value,unsigned length,bool hidden,bool digits,
                  const swkbd::Request *guest) {
    std::lock_guard lock(mutex);if(requested||opened||finished)return false;
    heading=title;original=value;maximum=std::min(512u,length);password=hidden;numpad=digits;
    if(guest)guest_request=*guest;
    else guest_request.reset();
    requested=true;ok=false;pad={};
    return true;
}
void request(const std::string &title,const std::string &value,unsigned length,bool hidden,bool digits) {
    queue(title,value,length,hidden,digits,nullptr);
}
bool request(const swkbd::Request &guest) {
    return queue(guest.hint,guest.initial,guest.max_len>0?guest.max_len:63,guest.password,guest.numpad,&guest);
}
void input(const VPADStatus &p){std::lock_guard lock(mutex);const auto trigger=pad.trigger;pad=p;pad.trigger|=trigger;}
void buttons(unsigned trigger,unsigned hold){std::lock_guard lock(mutex);pad.trigger|=trigger;other_hold=hold;}
void no_gamepad(){input({});}
bool active(){std::lock_guard lock(mutex);return requested||opened||finished;}
bool take(std::string &out,bool &accepted,bool guest){
    std::lock_guard lock(mutex);
    if(!finished || guest!=guest_request.has_value())return false;
    out=text;accepted=ok;finished=false;
    return true;
}
bool draw(void (*target)()){
    std::lock_guard lock(mutex);
    if(!requested&&!opened)return false;
    if(requested){
        requested=false;drawn=false;
        step("opening");
        if(guest_request && guest_request->valid==4 && guest_request->max_len>static_cast<int>(maximum))return unavailable("a longer text than the Wii U keyboard takes");
        // WUT dynamically loads swkbd.rpl and restores its temporary allocator.
        OSDynLoad_Module module{};void *entry=nullptr;
        if(wiiu::debug_flag("cemu") || OSDynLoad_Acquire("swkbd.rpl",&module)!=OS_DYNLOAD_OK)return unavailable("no swkbd.rpl");
        const bool available=OSDynLoad_FindExport(module,OS_DYNLOAD_EXPORT_FUNC,"SwkbdCreate__3RplFPUcQ3_2nn5swkbd10RegionTypeUiP8FSClient",&entry)==OS_DYNLOAD_OK&&entry;
        void *other=nullptr;
        can_state=OSDynLoad_FindExport(module,OS_DYNLOAD_EXPORT_FUNC,"SwkbdGetStateInputForm__3RplFv",&other)==OS_DYNLOAD_OK&&other;
        other=nullptr;
        can_mute=OSDynLoad_FindExport(module,OS_DYNLOAD_EXPORT_FUNC,"SwkbdMuteAllSound__3RplFb",&other)==OS_DYNLOAD_OK&&other;
        OSDynLoad_Release(module);
        if(!available)return unavailable("swkbd.rpl has no SwkbdCreate");
        // 26 MB (WUT's fixed 0x1980000), held only while the keyboard is up
        const auto bytes=nn::swkbd::GetWorkMemorySize(0);
        memory=wiiu::gfx_memalign(64,bytes);
        client=static_cast<FSClient*>(memalign(64,sizeof(FSClient)));
        if(!memory||!client){if(client){free(client);client=nullptr;}return unavailable("no memory for the Wii U keyboard");}
        std::memset(client,0,sizeof *client);
        if(FSAddClient(client,FS_ERROR_FLAG_NONE)<0){free(client);client=nullptr;return unavailable("no file client for the Wii U keyboard");}
        int language=guest_request?kernel::cfg_language():1;
        nn::swkbd::CreateArg create;create.workMemory=memory;create.fsClient=client;create.regionType=region_of(language);
        step("creating");
        native_created=nn::swkbd::Create(create);
        if(!native_created&&create.regionType!=nn::swkbd::RegionType::USA){  // a console without that region's keyboard
            LOG("[keyboard] no keyboard for language %d, the American one\n",language);
            language=1;create.regionType=nn::swkbd::RegionType::USA;
            native_created=nn::swkbd::Create(create);
        }
        if(!native_created)return unavailable("the Wii U keyboard couldn't be made");
        if(can_mute)nn::swkbd::MuteAllSound(true);  // its click for OK would still play when its samples are freed
        nn::swkbd::AppearArg appear{};
        appear.keyboardArg.configArg.keyboardMode=numpad?nn::swkbd::KeyboardMode::Numpad:guest_request?nn::swkbd::KeyboardMode::Full:nn::swkbd::KeyboardMode::Utf8;
        appear.keyboardArg.configArg.languageType=static_cast<nn::swkbd::LanguageType>(language);  // numbered as the 3DS numbers them
        appear.keyboardArg.configArg.disableNewLine=true;
        appear.keyboardArg.configArg.showWordSuggestions=false;
        appear.inputFormArg.maxTextLength=maximum;
        appear.inputFormArg.passwordMode=password?nn::swkbd::PasswordMode::Hide:nn::swkbd::PasswordMode::Clear;
        appear.inputFormArg.higlightInitialText=true;
        std::fill(std::begin(initial_text),std::end(initial_text),0);
        if(guest_request)widen(original,initial_text,maximum);
        else for(size_t i=0;i<std::min<size_t>(original.size(),maximum);i++)initial_text[i]=static_cast<unsigned char>(original[i]);
        appear.inputFormArg.initialText=initial_text;
        // no hintText: the one build that set it hung on a console as the keyboard opened (2026-12-20)
        step("appearing");
        if(!nn::swkbd::AppearInputForm(appear))return unavailable("the Wii U keyboard didn't appear");
        wiiu::log_soon=true;LOG("[keyboard] the Wii U keyboard\n");
        opened=true;
        if(guest_request)nn::swkbd::SetEnableOkButton(swkbd::confirmable(*guest_request,narrow(initial_text,maximum)));
    }
    VPADStatus all=pad;all.hold|=other_hold;
    if(closing)all={};  // the player is done
    nn::swkbd::ControllerInfo info;info.vpad=&all;
    nn::swkbd::Calc(info);pad.trigger=0;
    if(nn::swkbd::IsNeedCalcSubThreadFont())nn::swkbd::CalcSubThreadFont();
    if(nn::swkbd::IsNeedCalcSubThreadPredict())nn::swkbd::CalcSubThreadPredict();
    if(closing){
        // Consoles crashed the moment a name was confirmed, when the keyboard was destroyed in that same frame (issues #319, #386, #480):
        // it fades out first, as in the console's own software
        ++closing;
        const bool hidden=can_state&&nn::swkbd::GetStateInputForm()==nn::swkbd::State::Hidden;
        if(closing>CLOSE_LEAST&&(hidden||!can_state||closing>CLOSE_MOST)){
            LOG("[keyboard] closing after %u frames%s\n",closing,hidden||!can_state?"":", still not hidden");
            release_native();
            wiiu::log_soon=true;LOG("[keyboard] closed\n");
            opened=false;finished=true;
            return true;
        }
        if(target)target();
        nn::swkbd::DrawDRC();
        return true;
    }
    bool accept=nn::swkbd::IsDecideOkButton(nullptr);
    const bool cancel=nn::swkbd::IsDecideCancelButton(nullptr) && (!guest_request || guest_request->can_cancel);
    std::string submitted;
    if(guest_request){
        const char16_t *p=nn::swkbd::GetInputFormString();
        const bool fits=p && std::char_traits<char16_t>::length(p)<=maximum;
        if(fits)submitted=narrow(p,maximum);
        const bool valid=fits && swkbd::confirmable(*guest_request,submitted);
        nn::swkbd::SetEnableOkButton(valid);
        accept=accept && valid;
    }else if(accept){
        const char16_t *p=nn::swkbd::GetInputFormString();
        for(unsigned i=0;p&&i<maximum&&p[i];i++){
            unsigned c=p[i];if(c>=32&&c<127)submitted+=char(c);
        }
    }
    if(accept||cancel){
        text=accept?std::move(submitted):std::string{};
        ok=accept;nn::swkbd::DisappearInputForm();closing=1;
        wiiu::log_soon=true;LOG("[keyboard] the player is done: fading out\n");  // kept by the card thread before it closes
    }
    // DrawTV draws nothing for a keyboard worked from the GamePad: the caller puts the GamePad's picture on the TV
    if(target)target();
    nn::swkbd::DrawDRC();
    if(!drawn){drawn=true;step("first picture drawn");}
    return true;
}
}
