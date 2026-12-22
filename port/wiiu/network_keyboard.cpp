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
namespace wiiu::network_keyboard {
namespace {
std::mutex mutex;
bool requested,opened,fallback,finished,ok,native_created;
std::string heading,text,original;
unsigned maximum=128;
bool password,numpad;
std::optional<swkbd::Request> guest_request;
VPADStatus pad{};
unsigned others_hold,others_trigger;  // the other controllers' buttons, as the GamePad's
void *memory;
FSClient *client;
bool can_state,can_mute;  // what this swkbd.rpl has
unsigned closing;  // frames since the player was done, while the keyboard fades out
constexpr unsigned CLOSE_LEAST=15,CLOSE_MOST=120;
char16_t initial_text[513]{};
void release_native() {
    // Destroy unloads swkbd.rpl and its memory goes back to the heap, so nothing may still draw or play from them
    if(native_created){GX2DrawDone();nn::swkbd::Destroy();}
    native_created=false;closing=0;
    if(client){FSDelClient(client,FS_ERROR_FLAG_NONE);free(client);client=nullptr;}
    free(memory);memory=nullptr;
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
    requested=true;fallback=false;ok=false;pad={};others_hold=others_trigger=0;
    return true;
}
void request(const std::string &title,const std::string &value,unsigned length,bool hidden,bool digits) {
    queue(title,value,length,hidden,digits,nullptr);
}
bool request(const swkbd::Request &guest) {
    return queue(guest.hint,guest.initial,guest.max_len>0?guest.max_len:63,guest.password,guest.numpad,&guest);
}
void input(const VPADStatus &p){std::lock_guard lock(mutex);const auto trigger=pad.trigger;pad=p;pad.trigger|=trigger;}
void controllers(unsigned hold,unsigned trigger){std::lock_guard lock(mutex);others_hold=hold;others_trigger|=trigger;}
bool active(){std::lock_guard lock(mutex);return requested||opened||finished;}
bool take(std::string &out,bool &accepted,bool guest){
    std::lock_guard lock(mutex);
    if(!finished || guest!=guest_request.has_value())return false;
    out=text;accepted=ok;finished=false;
    return true;
}
bool draw(void (*target)(bool)){
    std::lock_guard lock(mutex);
    if(!requested&&!opened)return false;
    if(fallback)return false;
    if(requested){
        requested=false;
        if(guest_request && guest_request->valid==4 && guest_request->max_len>static_cast<int>(maximum)){
            fallback=opened=true;
            return false;
        }
        // WUT dynamically loads swkbd.rpl and restores its temporary allocator.
        // Cemu and consoles without that system module use the existing overlay.
        OSDynLoad_Module module{};void *entry=nullptr;
        if(wiiu::debug_flag("cemu") || OSDynLoad_Acquire("swkbd.rpl",&module)!=OS_DYNLOAD_OK){wiiu::log_soon=true;LOG("[keyboard] no swkbd.rpl: the overlay\n");fallback=opened=true;return false;}
        const bool available=OSDynLoad_FindExport(module,OS_DYNLOAD_EXPORT_FUNC,"SwkbdCreate__3RplFPUcQ3_2nn5swkbd10RegionTypeUiP8FSClient",&entry)==OS_DYNLOAD_OK&&entry;
        void *other=nullptr;
        can_state=OSDynLoad_FindExport(module,OS_DYNLOAD_EXPORT_FUNC,"SwkbdGetStateInputForm__3RplFv",&other)==OS_DYNLOAD_OK&&other;
        other=nullptr;
        can_mute=OSDynLoad_FindExport(module,OS_DYNLOAD_EXPORT_FUNC,"SwkbdMuteAllSound__3RplFb",&other)==OS_DYNLOAD_OK&&other;
        OSDynLoad_Release(module);
        if(!available){wiiu::log_soon=true;LOG("[keyboard] swkbd.rpl has no SwkbdCreate: the overlay\n");fallback=opened=true;return false;}
        const auto bytes=nn::swkbd::GetWorkMemorySize(0);
        // WUT asks a fixed 0x1980000 (26 MB, nn::swkbd::GetWorkMemorySize): a cap at 16 MB had every request fall back to the overlay (2026-12-12)
        if(bytes<=32*1024*1024)memory=memalign(64,bytes);
        client=static_cast<FSClient*>(memalign(64,sizeof(FSClient)));
        if(!memory||!client){wiiu::log_soon=true;LOG("[keyboard] no %u bytes for the Wii U keyboard: the overlay\n",(unsigned)bytes);if(client){free(client);client=nullptr;}free(memory);memory=nullptr;fallback=opened=true;return false;}
        std::memset(client,0,sizeof *client);
        if(FSAddClient(client,FS_ERROR_FLAG_NONE)<0){free(client);client=nullptr;free(memory);memory=nullptr;fallback=opened=true;return false;}
        nn::swkbd::CreateArg create;create.workMemory=memory;create.fsClient=client;create.regionType=nn::swkbd::RegionType::USA;
        native_created=nn::swkbd::Create(create);
        if(!native_created){wiiu::log_soon=true;LOG("[keyboard] the Wii U keyboard couldn't be made (%u bytes of work memory): the overlay\n",(unsigned)bytes);release_native();fallback=opened=true;return false;}
        if(can_mute)nn::swkbd::MuteAllSound(true);  // its click for OK would still play when its samples are freed
        nn::swkbd::AppearArg appear{};
        appear.keyboardArg.configArg.keyboardMode=numpad?nn::swkbd::KeyboardMode::Numpad:nn::swkbd::KeyboardMode::Utf8;
        appear.keyboardArg.configArg.disableNewLine=true;
        appear.keyboardArg.configArg.showWordSuggestions=false;
        appear.inputFormArg.maxTextLength=maximum;
        appear.inputFormArg.passwordMode=password?nn::swkbd::PasswordMode::Hide:nn::swkbd::PasswordMode::Clear;
        appear.inputFormArg.higlightInitialText=true;
        std::fill(std::begin(initial_text),std::end(initial_text),0);
        if(guest_request)widen(original,initial_text,maximum);
        else for(size_t i=0;i<std::min<size_t>(original.size(),maximum);i++)initial_text[i]=static_cast<unsigned char>(original[i]);
        appear.inputFormArg.initialText=initial_text;
        if(!nn::swkbd::AppearInputForm(appear)){wiiu::log_soon=true;LOG("[keyboard] the Wii U keyboard didn't appear: the overlay\n");release_native();fallback=opened=true;return false;}
        wiiu::log_soon=true;LOG("[keyboard] the Wii U keyboard\n");
        opened=true;
        if(guest_request)nn::swkbd::SetEnableOkButton(swkbd::confirmable(*guest_request,narrow(initial_text,maximum)));
    }
    if(closing){pad={};others_hold=others_trigger=0;}  // the player is done
    VPADStatus all=pad;all.hold|=others_hold;all.trigger|=others_trigger;
    nn::swkbd::ControllerInfo info;info.vpad=&all;
    nn::swkbd::Calc(info);pad.trigger=0;others_trigger=0;
    if(nn::swkbd::IsNeedCalcSubThreadFont())nn::swkbd::CalcSubThreadFont();
    if(nn::swkbd::IsNeedCalcSubThreadPredict())nn::swkbd::CalcSubThreadPredict();
    const auto show=[&]{
        if(target)target(true);
        nn::swkbd::DrawTV();
        if(target)target(false);
        nn::swkbd::DrawDRC();
    };
    if(closing){
        // Consoles crashed the moment a name was confirmed, when the keyboard was destroyed in that same frame (issues #319, #386, #480):
        // it fades out first, as in the console's own software (found and tried on a Wii U by sennecaelen, PR #489)
        ++closing;
        const bool hidden=can_state&&nn::swkbd::GetStateInputForm()==nn::swkbd::State::Hidden;
        if(closing>CLOSE_LEAST&&(hidden||!can_state||closing>CLOSE_MOST)){
            LOG("[keyboard] closed after %u frames%s\n",closing,hidden||!can_state?"":", still not hidden");
            release_native();
            wiiu::log_soon=true;opened=false;finished=true;
            return true;
        }
        show();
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
        wiiu::log_soon=true;LOG("[keyboard] the player is done: fading out\n");
    }
    show();
    return true;
}
bool fallback_pending(){std::lock_guard lock(mutex);return fallback&&opened;}
void fallback_finish(const std::string &value,bool accepted){std::lock_guard lock(mutex);text=value;ok=accepted;opened=requested=fallback=false;finished=true;}
std::string label(){std::lock_guard lock(mutex);return heading;}
std::string initial(){std::lock_guard lock(mutex);return original;}
unsigned limit(){std::lock_guard lock(mutex);return maximum;}
bool secret(){std::lock_guard lock(mutex);return password;}
bool numeric(){std::lock_guard lock(mutex);return numpad;}
}
