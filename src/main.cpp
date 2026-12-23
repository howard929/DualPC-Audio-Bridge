#define NOMINMAX
#include "engine.h"
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <dwmapi.h>
#include "panel_layout.h"
#include "gain_input.h"
#include <windowsx.h>
#include <memory>
#include <vector>
#include <string>
#include <algorithm>
#include <filesystem>
#include <cwchar>
#include <cstdint>
#include <map>
#pragma comment(lib,"comctl32.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"advapi32.lib")
#pragma comment(lib,"avrt.lib")
#pragma comment(lib,"dwmapi.lib")
namespace {
constexpr UINT WM_TRAY=WM_APP+10;
constexpr UINT WM_SHOW_PANEL=WM_APP+12;
constexpr UINT_PTR METER_TIMER=1;
constexpr int HOTKEY_ID=42;
enum : int {C_DESK=100,C_MIC,C_OUT,C_DGAIN,C_MGAIN,C_CHANNEL,C_RATE,C_MUTE,C_ADV,C_RUN,C_EXIT,
    C_BUFFER,C_DDELAY,C_MDELAY,C_ODELAY,C_HOTEN,C_HOTKEY,C_BOOT,C_RESTORE,C_RECONNECT,C_NOTIFY,C_LANG,C_REFRESH,C_APPLY,C_THEME,C_RESET};
constexpr int PANEL_W=bridgePanelWidth, COMPACT_H=bridgeCompactHeight, FULL_H=bridgeExpandedHeight;
constexpr wchar_t APP[]=L"DualPC Audio Bridge";
struct Settings {
    Config audio;
    bool english=false,boot=false,restore=true,wanted=false,notify=true,hotEnable=true;
    int theme=0; // 0 system, 1 light, 2 dark
    WORD hot=MAKEWORD('M',HOTKEYF_CONTROL|HOTKEYF_SHIFT);
};
struct Entry { std::wstring id,label,format; };
struct UI {
    HWND hwnd=nullptr;
    HFONT font=nullptr,heading=nullptr,smallFont=nullptr,sectionFont=nullptr;
    HBRUSH bgBrush=nullptr,cardBrush=nullptr,fieldBrush=nullptr;
    bool dark=false,anchorSet=false,below=false,modal=false,saveWarning=false;
    int anchorX=0,anchorY=0; PanelRect work{};
    std::unique_ptr<Engine> engine;
    Settings s;
    std::wstring ini,writeIni,writeBuffer;
    bool writeOk=true;
    std::vector<Entry> desks,mics,outs;
    std::vector<HWND> normal,advanced;
    HWND status=nullptr,detail=nullptr,dlabel=nullptr,mlabel=nullptr,olabel=nullptr,dnum=nullptr,mnum=nullptr;
    HWND meters[4]{};
    HWND rateLabel=nullptr,tooltip=nullptr;
    HWND gainEdit=nullptr;int gainEditId=0;
    std::map<HWND,std::wstring> tips;
    std::wstring autoRate;
    NOTIFYICONDATAW tray{};
    bool trayAdded=false,expanded=false,building=false,exiting=false,hotRegistered=false,hotWarning=false;
    int dpi=96; int systemDpi=96;
    State last=State::Stopped;
    int trayState=-1;
    DWORD lastNotice=0,lastHidden=0;
    std::wstring lastNoticeText;
};
UI u;
int px(int n){return MulDiv(n,u.dpi,96);}
const wchar_t* tr(const wchar_t* zh,const wchar_t* en){return u.s.english?en:zh;}
std::wstring getstr(const wchar_t* key,const wchar_t* def=L""){
    wchar_t b[2048]{};GetPrivateProfileStringW(L"Bridge",key,def,b,2048,u.ini.c_str());return b;
}
int getnum(const wchar_t* k,int d,int lo,int hi){
    auto v=getstr(k,std::to_wstring(d).c_str());wchar_t* end=nullptr;long n=wcstol(v.c_str(),&end,10);
    if(end==v.c_str()||*end)return d;return std::clamp(static_cast<int>(n),lo,hi);
}
void put(const wchar_t* k,const std::wstring& v){u.writeBuffer+=k;u.writeBuffer+=L"=";for(wchar_t ch:v)if(ch!=L'\r'&&ch!=L'\n')u.writeBuffer+=ch;u.writeBuffer+=L"\r\n";}
void putnum(const wchar_t* k,int n){put(k,std::to_wstring(n));}
void load(){
    auto& s=u.s;auto& a=s.audio;
    a.desktop=getstr(L"Desktop");a.mic=getstr(L"Mic");a.output=getstr(L"Output");
    a.rate=getnum(L"Rate",0,0,192000);if(a.rate!=0&&a.rate!=44100&&a.rate!=48000&&a.rate!=96000&&a.rate!=192000)a.rate=0;
    a.buffer=getnum(L"Buffer",20,10,80);if(a.buffer!=10&&a.buffer!=20&&a.buffer!=40&&a.buffer!=80)a.buffer=20;
    a.desktopDelay=getnum(L"DesktopDelay",0,0,1000);a.micDelay=getnum(L"MicDelay",0,0,1000);a.outputDelay=getnum(L"OutputDelay",0,0,1000);
    a.channel=getnum(L"MicChannel",0,0,2);a.desktopGain=getnum(L"DesktopGain",100,0,150);a.micGain=getnum(L"MicGain",100,0,150);
    a.micMuted=getnum(L"MicMuted",0,0,1)!=0;a.reconnect=getnum(L"Reconnect",1,0,1)!=0;
    s.english=getnum(L"English",0,0,1)!=0;s.boot=getnum(L"Boot",0,0,1)!=0;s.restore=getnum(L"Restore",1,0,1)!=0;
    s.wanted=getnum(L"Wanted",0,0,1)!=0;s.notify=getnum(L"Notify",1,0,1)!=0;s.hotEnable=getnum(L"HotEnable",1,0,1)!=0;
    s.hot=static_cast<WORD>(getnum(L"Hotkey",MAKEWORD('M',HOTKEYF_CONTROL|HOTKEYF_SHIFT),0,65535));
    s.theme=getnum(L"Theme",0,0,2);
}
bool createUnicodeIni(const std::wstring& path){
    HANDLE f=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    WORD bom=0xfeff;DWORD bytes=0;bool ok=WriteFile(f,&bom,2,&bytes,nullptr)&&bytes==2;
    CloseHandle(f);if(!ok)DeleteFileW(path.c_str());return ok;
}
void notify(const std::wstring&,const std::wstring&,bool);
void save(){
    if(u.ini.empty())return;
    u.writeIni=u.ini+L".tmp";DeleteFileW(u.writeIni.c_str());
    u.writeBuffer=L"\xfeff[Bridge]\r\n";
    {
    auto& s=u.s;auto& a=s.audio;
    put(L"Desktop",a.desktop);put(L"Mic",a.mic);put(L"Output",a.output);putnum(L"Rate",a.rate);putnum(L"Buffer",a.buffer);
    putnum(L"DesktopDelay",a.desktopDelay);putnum(L"MicDelay",a.micDelay);putnum(L"OutputDelay",a.outputDelay);putnum(L"MicChannel",a.channel);
    putnum(L"DesktopGain",a.desktopGain);putnum(L"MicGain",a.micGain);putnum(L"MicMuted",a.micMuted);putnum(L"Reconnect",a.reconnect);
    putnum(L"English",s.english);putnum(L"Boot",s.boot);putnum(L"Restore",s.restore);putnum(L"Wanted",s.wanted);
    putnum(L"Notify",s.notify);putnum(L"HotEnable",s.hotEnable);putnum(L"Hotkey",s.hot);putnum(L"Theme",s.theme);
    HANDLE f=CreateFileW(u.writeIni.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    u.writeOk=false;
    if(f!=INVALID_HANDLE_VALUE){DWORD bytes=0;DWORD len=static_cast<DWORD>(u.writeBuffer.size()*sizeof(wchar_t));u.writeOk=WriteFile(f,u.writeBuffer.data(),len,&bytes,nullptr)&&bytes==len;CloseHandle(f);}
    if(u.writeOk)u.writeOk=MoveFileExW(u.writeIni.c_str(),u.ini.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=FALSE;
    }
    if(!u.writeOk){DeleteFileW(u.writeIni.c_str());if(!u.saveWarning){u.saveWarning=true;notify(tr(L"配置保存失败",L"Settings save failed"),tr(L"无法写入 AppData 配置。",L"Unable to write AppData settings."),true);}}
    else u.saveWarning=false;
}
std::wstring modulePath(){wchar_t b[32768]{};GetModuleFileNameW(nullptr,b,32768);return b;}
bool setupConfig(){
    PWSTR raw=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&raw)))return false;
    std::filesystem::path dir=std::filesystem::path(raw)/L"DualPC Audio Bridge";CoTaskMemFree(raw);
    std::error_code ec;std::filesystem::create_directories(dir,ec);if(ec)return false;
    u.ini=(dir/L"settings.ini").wstring();
    if(GetFileAttributesW(u.ini.c_str())!=INVALID_FILE_ATTRIBUTES)return true;
    auto legacy=(std::filesystem::path(modulePath()).parent_path()/L"DualPC-Audio-Bridge.ini").wstring();
    if(GetFileAttributesW(legacy.c_str())!=INVALID_FILE_ATTRIBUTES){
        // Never overwrite an existing new profile or delete the old one.
        auto temporary=u.ini+L".migration";DeleteFileW(temporary.c_str());
        if(!CopyFileW(legacy.c_str(),temporary.c_str(),TRUE))return false;
        if(!MoveFileExW(temporary.c_str(),u.ini.c_str(),MOVEFILE_WRITE_THROUGH)){DeleteFileW(temporary.c_str());return false;}
        return true;
    }
    return createUnicodeIni(u.ini);
}
bool setAutostart(bool enabled){
    HKEY key=nullptr;
    if(RegCreateKeyExW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Run",0,nullptr,0,KEY_SET_VALUE,nullptr,&key,nullptr)!=ERROR_SUCCESS)return false;
    LONG r;
    if(enabled){auto command=L"\""+modulePath()+L"\" --autostart";r=RegSetValueExW(key,L"DualPC Audio Bridge",0,REG_SZ,reinterpret_cast<const BYTE*>(command.c_str()),static_cast<DWORD>((command.size()+1)*sizeof(wchar_t)));}
    else{r=RegDeleteValueW(key,L"DualPC Audio Bridge");if(r==ERROR_FILE_NOT_FOUND)r=ERROR_SUCCESS;}
    RegCloseKey(key);return r==ERROR_SUCCESS;
}
void notify(const std::wstring& title,const std::wstring& msg,bool error=false){
    if(!u.s.notify||!u.trayAdded||u.exiting)return;
    DWORD now=GetTickCount();
    if(msg==u.lastNoticeText&&now-u.lastNotice<30000)return;
    u.lastNotice=now;u.lastNoticeText=msg;
    auto n=u.tray;n.uFlags=NIF_INFO;
    wcsncpy_s(n.szInfoTitle,title.c_str(),_TRUNCATE);wcsncpy_s(n.szInfo,msg.c_str(),_TRUNCATE);
    n.dwInfoFlags=error?NIIF_WARNING:NIIF_INFO;
    Shell_NotifyIconW(NIM_MODIFY,&n);
}
COLORREF bg(){return u.dark?RGB(28,28,30):RGB(246,246,248);}
COLORREF card(){return u.dark?RGB(44,44,46):RGB(255,255,255);}
COLORREF field(){return u.dark?RGB(58,58,60):RGB(240,240,242);}
COLORREF ink(){return u.dark?RGB(244,244,247):RGB(28,28,31);}
COLORREF secondary(){return u.dark?RGB(174,174,183):RGB(105,105,110);}
COLORREF accent(){return u.dark?RGB(65,143,255):RGB(35,116,224);}
COLORREF green(){return u.dark?RGB(77,205,130):RGB(35,155,85);}
COLORREF red(){return u.dark?RGB(255,110,110):RGB(195,50,57);}
void rounded(HDC dc,RECT r,COLORREF color,int radius){
    HBRUSH b=CreateSolidBrush(color);HGDIOBJ ob=SelectObject(dc,b),op=SelectObject(dc,GetStockObject(NULL_PEN));
    RoundRect(dc,r.left,r.top,r.right,r.bottom,radius,radius);SelectObject(dc,op);SelectObject(dc,ob);DeleteObject(b);
}
void fill(HDC dc,RECT r,COLORREF color){
    HBRUSH b=CreateSolidBrush(color);FillRect(dc,&r,b);DeleteObject(b);
}
bool systemDark(){
    DWORD v=1,n=sizeof(v);
    RegGetValueW(HKEY_CURRENT_USER,LR"(Software\Microsoft\Windows\CurrentVersion\Themes\Personalize)",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&v,&n);
    return v==0;
}
void themeRefresh(){
    u.dark=u.s.theme==2||(u.s.theme==0&&systemDark());
    for(auto b:{u.bgBrush,u.cardBrush,u.fieldBrush})if(b)DeleteObject(b);
    u.bgBrush=CreateSolidBrush(bg());u.cardBrush=CreateSolidBrush(card());u.fieldBrush=CreateSolidBrush(field());
    BOOL dark=u.dark;DwmSetWindowAttribute(u.hwnd,20,&dark,sizeof(dark));
    int corner=2;DwmSetWindowAttribute(u.hwnd,33,&corner,sizeof(corner)); // Win11 native corners when supported
    if(u.hwnd)RedrawWindow(u.hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_ERASE);
}
void drawCard(HDC dc,int x,int y,int w,int h){rounded(dc,{px(x),px(y),px(x+w),px(y+h)},card(),px(22));}
void glyph(HDC dc,int x,int y,int kind,COLORREF color){
    HPEN pen=CreatePen(PS_SOLID,std::max(1,px(1)),color);auto op=SelectObject(dc,pen);auto ob=SelectObject(dc,GetStockObject(NULL_BRUSH));
    auto line=[&](int a,int b,int c,int d){MoveToEx(dc,x+px(a),y+px(b),nullptr);LineTo(dc,x+px(c),y+px(d));};
    auto rect=[&](int a,int b,int c,int d){RoundRect(dc,x+px(a),y+px(b),x+px(c),y+px(d),px(3),px(3));};
    if(kind==0){rect(1,2,13,10);line(7,10,7,13);line(4,13,10,13);}
    else if(kind==1){rect(5,1,10,10);Arc(dc,x+px(2),y+px(3),x+px(13),y+px(13),x+px(2),y+px(7),x+px(13),y+px(7));line(7,13,7,15);line(4,15,11,15);}
    else if(kind==2){rect(1,3,7,9);rect(9,6,15,12);line(7,6,9,8);line(4,9,4,13);line(12,2,12,6);}
    else if(kind==3){line(1,6,4,6);line(1,6,1,10);line(1,10,4,10);line(4,6,8,3);line(4,10,8,13);line(8,3,8,13);Arc(dc,x+px(5),y+px(3),x+px(14),y+px(13),x+px(10),y+px(13),x+px(10),y+px(3));}
    else if(kind==4){Arc(dc,x+px(2),y+px(2),x+px(14),y+px(14),x+px(13),y+px(5),x+px(6),y+px(2));line(13,1,13,6);line(9,6,13,6);}
    else if(kind==5){rect(3,3,12,12);}
    else if(kind==6){line(4,2,4,13);line(4,2,12,7);line(12,7,4,13);}
    else if(kind==7){line(3,2,13,12);rect(5,1,10,10);line(7,10,7,14);}
    SelectObject(dc,ob);SelectObject(dc,op);DeleteObject(pen);
}
bool onCard(HWND h){
    RECT r{};GetWindowRect(h,&r);POINT pt{r.left,r.top};ScreenToClient(u.hwnd,&pt);
    int y=MulDiv(pt.y,96,u.dpi);
    return (y>=65&&y<194)||(y>=205&&y<377)||(y>=388&&y<502)||
      (u.expanded&&((y>=572&&y<695)||(y>=707&&y<761)||(y>=773&&y<829)||(y>=841&&y<875)));
}
void drawPanel(HDC dc){
    RECT r{};GetClientRect(u.hwnd,&r);FillRect(dc,&r,u.bgBrush);
    rounded(dc,{px(15),px(13),px(49),px(47)},accent(),px(14));
    const int bars[]={9,16,23,15,8};for(int i=0;i<5;++i)rounded(dc,{px(21+5*i),px(30-bars[i]/2),px(23+5*i),px(30+(bars[i]+1)/2)},RGB(255,255,255),px(2));
    COLORREF stateColor=u.last==State::Running?green():u.last==State::Error?red():secondary();
    rounded(dc,{px(56),px(40),px(62),px(46)},stateColor,px(6));
    drawCard(dc,14,65,312,129);drawCard(dc,14,205,312,172);drawCard(dc,14,388,312,114);
    for(auto y:{77,217,400})glyph(dc,25,y,y==77?0:y==217?1:2,secondary());
    glyph(dc,25,148,3,secondary());glyph(dc,25,329,3,secondary());
    if(u.expanded){drawCard(dc,14,572,312,123);drawCard(dc,14,707,312,54);drawCard(dc,14,773,312,56);drawCard(dc,14,841,312,34);}
}
HWND item(int id){return GetDlgItem(u.hwnd,id);}
void tip(HWND h,const std::wstring& text){
    if(!u.tooltip||!h)return;
    auto found=u.tips.find(h);bool exists=found!=u.tips.end();u.tips[h]=text;
    TOOLINFOW ti{};ti.cbSize=sizeof(ti);ti.uFlags=TTF_IDISHWND|TTF_SUBCLASS;ti.hwnd=u.hwnd;ti.uId=reinterpret_cast<UINT_PTR>(h);ti.lpszText=u.tips[h].data();
    SendMessageW(u.tooltip,exists?TTM_UPDATETIPTEXTW:TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&ti));
}
void label(HWND hwnd,const std::wstring& s){if(hwnd){SetWindowTextW(hwnd,s.c_str());if(hwnd==u.detail)tip(hwnd,s);}}

HWND control(const wchar_t* cls,const wchar_t* text,DWORD style,int x,int y,int w,int h,int id=0,bool adv=false,DWORD ex=0){
    HWND hwnd=CreateWindowExW(ex,cls,text,WS_CHILD|WS_VISIBLE|style,px(x),px(y),px(w),px(h),u.hwnd,reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(hwnd,WM_SETFONT,reinterpret_cast<WPARAM>(u.font),TRUE);
    (adv?u.advanced:u.normal).push_back(hwnd);return hwnd;
}
HWND txt(const wchar_t* t,int x,int y,int w,int h,bool adv=false){return control(L"STATIC",t,SS_LEFT|SS_ENDELLIPSIS|SS_NOTIFY,x,y,w,h,0,adv);}
HWND button(const wchar_t* t,int x,int y,int w,int h,int id,bool adv=false){return control(L"BUTTON",t,BS_OWNERDRAW|WS_TABSTOP,x,y,w,h,id,adv);}
LRESULT CALLBACK paintCombo(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,paintCombo,id);return DefSubclassProc(h,msg,w,l);}
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);RECT r{};GetClientRect(h,&r);
        FillRect(dc,&r,u.cardBrush);int ctrlId=GetDlgCtrlID(h);bool flat=ctrlId==C_CHANNEL||ctrlId==C_RATE;rounded(dc,r,flat?card():field(),px(10));
        wchar_t text[2048]{};GetWindowTextW(h,text,2048);if(!*text){LRESULT sel=SendMessageW(h,CB_GETCURSEL,0,0);if(sel!=CB_ERR){LRESULT n=SendMessageW(h,CB_GETLBTEXTLEN,sel,0);if(n>0&&n<2048)SendMessageW(h,CB_GETLBTEXT,sel,reinterpret_cast<LPARAM>(text));}}std::wstring shown=text;
        if(ctrlId==C_RATE&&SendMessageW(h,CB_GETCURSEL,0,0)==0&&!u.autoRate.empty())shown=u.autoRate;
        if(ctrlId==C_OUT&&shown.find(L" (NVIDIA High Definition Audio)")!=std::wstring::npos)shown.erase(shown.find(L" (NVIDIA High Definition Audio)"));
        RECT trc=r;trc.left+=px(flat?3:8);trc.right-=px(22);
        HGDIOBJ old=SelectObject(dc,u.font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,ink());
        DrawTextW(dc,shown.c_str(),-1,&trc,(ctrlId==C_RATE?DT_RIGHT:DT_LEFT)|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);SelectObject(dc,old);
        int cx=r.right-px(12),cy=(r.top+r.bottom)/2;
        HPEN pen=CreatePen(PS_SOLID,std::max(1,px(1)),secondary());auto op=SelectObject(dc,pen);
        MoveToEx(dc,cx-px(4),cy-px(2),nullptr);LineTo(dc,cx,cy+px(2));LineTo(dc,cx+px(4),cy-px(2));SelectObject(dc,op);DeleteObject(pen);
        EndPaint(h,&ps);return 0;
    }
    LRESULT ret=DefSubclassProc(h,msg,w,l);
    if(msg==CB_SETCURSEL||msg==CB_RESETCONTENT||msg==WM_KEYDOWN||msg==WM_LBUTTONUP||msg==WM_SETFOCUS||msg==WM_KILLFOCUS)InvalidateRect(h,nullptr,FALSE);
    return ret;
}
HWND combo(int x,int y,int w,int id,bool adv=false){
    auto h=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|CBS_OWNERDRAWFIXED|CBS_HASSTRINGS|WS_VSCROLL|WS_TABSTOP,x,y,w,180,id,adv);
    SendMessageW(h,CB_SETITEMHEIGHT,0,px(24));SendMessageW(h,CB_SETITEMHEIGHT,static_cast<WPARAM>(-1),px(adv?20:26));SetWindowSubclass(h,paintCombo,1,0);return h;
}
void add(HWND c,const std::wstring& s){SendMessageW(c,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(s.c_str()));}
void select(HWND c,int n){SendMessageW(c,CB_SETCURSEL,n,0);}
int selected(int id){return static_cast<int>(SendMessageW(item(id),CB_GETCURSEL,0,0));}
void checkBox(const wchar_t* text,int x,int y,int w,int id,bool checked){
    HWND c=control(L"BUTTON",text,BS_AUTOCHECKBOX|WS_TABSTOP,x,y,w,23,id,true);
    SendMessageW(c,BM_SETCHECK,checked?BST_CHECKED:BST_UNCHECKED,0);
}
bool checked(int id){return SendMessageW(item(id),BM_GETCHECK,0,0)==BST_CHECKED;}
HWND edit(int x,int y,int w,int id,int value){auto h=control(L"EDIT",std::to_wstring(value).c_str(),ES_NUMBER|ES_AUTOHSCROLL|WS_TABSTOP,x,y,w,23,id,true,WS_EX_CLIENTEDGE);SendMessageW(h,EM_SETLIMITTEXT,4,0);return h;}
int editValue(int id,int def){wchar_t b[24]{};GetWindowTextW(item(id),b,24);if(!*b)return def;return std::clamp(_wtoi(b),0,1000);}
RECT sliderChannel(HWND h){
    RECT ch{};SendMessageW(h,TBM_GETCHANNELRECT,0,reinterpret_cast<LPARAM>(&ch));
    if(ch.right<=ch.left){GetClientRect(h,&ch);ch.left+=px(7);ch.right-=px(7);}
    return ch;
}
void setSliderFromPointer(HWND h,int x){
    RECT ch=sliderChannel(h);int v=gainAtPixel(x,ch.left,ch.right);
    int current=static_cast<int>(SendMessageW(h,TBM_GETPOS,0,0));
    if(v!=current){
        SendMessageW(h,TBM_SETPOS,TRUE,v);
        SendMessageW(GetParent(h),WM_HSCROLL,MAKEWPARAM(TB_THUMBTRACK,v),reinterpret_cast<LPARAM>(h));
    }
    InvalidateRect(h,nullptr,FALSE);
}
void sliderEndTrack(HWND h){
    InvalidateRect(h,nullptr,FALSE);
    SendMessageW(GetParent(h),WM_HSCROLL,MAKEWPARAM(TB_ENDTRACK,0),reinterpret_cast<LPARAM>(h));
}
LRESULT CALLBACK paintBars(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,paintBars,id);return DefSubclassProc(h,msg,w,l);}
    if(id==1){
        // Replace the native trackbar's page-step mouse behavior with absolute positioning.
        // Native keyboard, focus, range and accessibility handling are still used.
        if(msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK){
            SetFocus(h);SetCapture(h);
            setSliderFromPointer(h,GET_X_LPARAM(l));
            if(GetCapture()!=h)sliderEndTrack(h);
            return 0;
        }
        if(msg==WM_MOUSEMOVE&&GetCapture()==h){
            if(w&MK_LBUTTON)setSliderFromPointer(h,GET_X_LPARAM(l));
            else ReleaseCapture();
            return 0;
        }
        if(msg==WM_LBUTTONUP){
            if(GetCapture()==h){setSliderFromPointer(h,GET_X_LPARAM(l));ReleaseCapture();}
            InvalidateRect(h,nullptr,FALSE);return 0;
        }
        if(msg==WM_CAPTURECHANGED){sliderEndTrack(h);return 0;}
        if(msg==WM_CANCELMODE&&GetCapture()==h){ReleaseCapture();return 0;}
    }
    if(msg==WM_ERASEBKGND)return 1;
    if(msg==WM_PAINT){
        PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);RECT r{};GetClientRect(h,&r);FillRect(dc,&r,u.cardBrush);
        if(id==1){
            RECT ch=sliderChannel(h);
            int v=static_cast<int>(SendMessageW(h,TBM_GETPOS,0,0));
            int center=gainPixel(v,ch.left,ch.right);
            LONG cy=(r.top+r.bottom)/2;RECT rail{ch.left,cy-px(2),ch.right,cy+px(2)};
            rounded(dc,rail,field(),px(4));rail.right=center;if(rail.right>rail.left)rounded(dc,rail,accent(),px(4));
            if(GetCapture()==h&&(GetKeyState(VK_LBUTTON)&0x8000))rounded(dc,{center-px(5),cy-px(5),center+px(5),cy+px(5)},accent(),px(10));
        }else{
            int v=static_cast<int>(SendMessageW(h,PBM_GETPOS,0,0));
            rounded(dc,r,field(),px(5));r.right=r.left+(r.right-r.left)*std::clamp(v,0,100)/100;
            if(v>0)rounded(dc,r,v>=98?red():v>=85?RGB(225,155,36):green(),px(5));
        }
        EndPaint(h,&ps);return 0;
    }
    LRESULT ret=DefSubclassProc(h,msg,w,l);
    if((id==1&&(msg==WM_MOUSEMOVE||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||msg==WM_CAPTURECHANGED||msg==WM_CANCELMODE||msg==WM_KEYDOWN||msg==TBM_SETPOS||msg==WM_SETFOCUS||msg==WM_KILLFOCUS))||(id==2&&msg==PBM_SETPOS))InvalidateRect(h,nullptr,FALSE);
    return ret;
}
void track(int x,int y,int w,int id,int value){
    auto c=control(TRACKBAR_CLASSW,L"",TBS_HORZ|TBS_NOTICKS|WS_TABSTOP,x,y,w,26,id);
    SendMessageW(c,TBM_SETRANGE,TRUE,MAKELONG(0,150));SendMessageW(c,TBM_SETLINESIZE,0,1);SendMessageW(c,TBM_SETPOS,TRUE,value);SetWindowSubclass(c,paintBars,1,0);
}
HWND meter(int x,int y,int w){auto c=control(PROGRESS_CLASSW,L"",PBS_SMOOTH,x,y,w,4);SendMessageW(c,PBM_SETRANGE32,0,100);SetWindowSubclass(c,paintBars,2,0);return c;}
std::wstring formatFor(const std::vector<Entry>& entries,const std::wstring& id,EDataFlow flow){
    if(id==L"@none")return tr(L"已禁用",L"Disabled");
    if(id==L"@unset")return L"—";
    if(id.empty())return describeDevice(L"",flow);
    for(auto& e:entries)if(e.id==id)return e.format.empty()?L"—":e.format;
    return L"—";
}
std::wstring compactFormat(std::wstring a){
    size_t p=a.find(L" Hz");if(p!=std::wstring::npos){try{auto n=std::stoi(a.substr(0,p));std::wstring k=std::to_wstring(n/1000);if(n%1000)k+=L"."+std::to_wstring((n%1000)/100);a.replace(0,p+3,k+L" kHz");}catch(...){}}
    while((p=a.find(L" / "))!=std::wstring::npos)a.replace(p,3,L" · ");
    return a;
}
std::wstring actualName(const std::vector<Entry>& entries,const std::wstring& selectedId,EDataFlow f){
    auto id=selectedId.empty()?defaultDevice(f):selectedId;
    for(const auto& e:entries)if(!id.empty()&&e.id==id)return e.label;
    return L"—";
}
std::wstring miniFormat(const std::wstring& full){
    auto p=full.find(L" · ");
    if(p==std::wstring::npos)return full;
    auto q=full.rfind(L" · ");
    auto channels=q==std::wstring::npos?L"":full.substr(q+3);
    if(channels==L"2 ch")channels=tr(L"立体声",L"Stereo");
    else if(channels==L"1 ch")channels=tr(L"单声道",L"Mono");
    return full.substr(0,p)+L" · "+channels;
}
void updateFormats(){
    auto desk=compactFormat(formatFor(u.desks,u.s.audio.desktop,eRender));
    auto mic=compactFormat(formatFor(u.mics,u.s.audio.mic,eCapture));
    auto out=compactFormat(formatFor(u.outs,u.s.audio.output.empty()?L"@unset":u.s.audio.output,eRender));
    label(u.dlabel,miniFormat(desk));label(u.mlabel,miniFormat(mic));label(u.olabel,out.substr(0,out.find(L" · ")));
    tip(u.dlabel,desk);tip(u.mlabel,mic);tip(u.olabel,out);
    auto dn=actualName(u.desks,u.s.audio.desktop,eRender),mn=actualName(u.mics,u.s.audio.mic,eCapture);
    auto on=u.s.audio.output.empty()?std::wstring(L"—"):actualName(u.outs,u.s.audio.output,eRender);
    tip(item(C_DESK),dn+L"\r\n"+desk);tip(item(C_MIC),mn+L"\r\n"+mic);tip(item(C_OUT),on+L"\r\n"+out);
    auto sample=out.substr(0,out.find(L" · "));u.autoRate=std::wstring(tr(L"自动",L"Auto"))+L" · "+sample;
    tip(item(C_RATE),tr(L"软件处理采样率（自动匹配输出设备）",L"Mixer rate (automatic matches output)"));
    InvalidateRect(item(C_RATE),nullptr,FALSE);
}
void populate(int id,std::vector<Entry>& entries,EDataFlow flow,const std::wstring& current,bool allowDefault,bool allowNone,bool isOutput){
    auto c=item(id);SendMessageW(c,CB_RESETCONTENT,0,0);entries.clear();
    if(isOutput)entries.push_back({L"",tr(L"请选择 HDMI / 输出设备",L"Select an HDMI / output device"),L""});
    if(allowDefault)entries.push_back({L"",tr(L"跟随系统默认设备",L"Follow system default"),L""});
    if(allowNone)entries.push_back({L"@none",tr(L"不捕获麦克风",L"Disable microphone"),L""});
    auto devices=enumerateDevices(flow);
    for(auto& d:devices)entries.push_back({d.id,d.name,d.format});
    int chosen=-1;
    for(size_t i=0;i<entries.size();++i)if(entries[i].id==current){chosen=static_cast<int>(i);break;}
    if(chosen<0&&!current.empty()){entries.push_back({current,tr(L"已断开的已保存设备",L"Saved device (disconnected)"),L""});chosen=static_cast<int>(entries.size()-1);}
    for(auto& e:entries)add(c,e.label);
    select(c,std::max(0,chosen));
}
void refreshDevices(){
    populate(C_DESK,u.desks,eRender,u.s.audio.desktop,true,false,false);
    populate(C_MIC,u.mics,eCapture,u.s.audio.mic,true,true,false);
    populate(C_OUT,u.outs,eRender,u.s.audio.output,false,false,true);
    updateFormats();
}
void updateMute(){
    label(item(C_MUTE),u.s.audio.micMuted?tr(L"取消静音",L"Unmute"):tr(L"静音",L"Mute"));
    if(u.engine)u.engine->micMuted=u.s.audio.micMuted;
}
void positionPanel();
void fit(){
    int height=u.expanded?FULL_H:COMPACT_H;
    for(HWND h:u.advanced)ShowWindow(h,u.expanded?SW_SHOW:SW_HIDE);
    MoveWindow(item(C_RUN),px(15),px(height-78),px(310),px(41),TRUE);
    MoveWindow(item(C_EXIT),px(15),px(height-33),px(310),px(23),TRUE);
    label(item(C_ADV),u.expanded?tr(L"收起高级设置  ▲",L"Hide advanced settings  ▲"):tr(L"高级设置  ▼",L"Advanced settings  ▼"));
    if(u.anchorSet)positionPanel();else SetWindowPos(u.hwnd,nullptr,0,0,px(PANEL_W),px(height),SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);
    InvalidateRect(u.hwnd,nullptr,TRUE);
}
HFONT font(int size,int weight,bool titleFont=false){return CreateFontW(-px(size),0,0,0,weight,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,titleFont||u.s.english?L"Segoe UI":L"Microsoft YaHei UI");}
HWND smallText(const wchar_t* text,int x,int y,int w,int h,bool adv=false){auto ctrl=txt(text,x,y,w,h,adv);SendMessageW(ctrl,WM_SETFONT,reinterpret_cast<WPARAM>(u.smallFont),TRUE);return ctrl;}
HWND sectionText(const wchar_t* text,int x,int y,int w,int h,bool adv=false){auto ctrl=txt(text,x,y,w,h,adv);SendMessageW(ctrl,WM_SETFONT,reinterpret_cast<WPARAM>(u.sectionFont),TRUE);return ctrl;}
HWND metaText(const wchar_t* text,int x,int y,int w,int h){
    auto c=control(L"STATIC",text,SS_RIGHT|SS_ENDELLIPSIS|SS_NOTIFY,x,y,w,h);SendMessageW(c,WM_SETFONT,reinterpret_cast<WPARAM>(u.smallFont),TRUE);return c;
}
// One temporary edit control is created only while the user edits a percentage.
bool applyGain(int id,int value,bool updateSlider){
    if(id!=C_DGAIN&&id!=C_MGAIN)return false;
    int v=std::clamp(value,0,150);
    int& stored=id==C_DGAIN?u.s.audio.desktopGain:u.s.audio.micGain;
    bool changed=stored!=v;stored=v;
    if(u.engine){if(id==C_DGAIN)u.engine->desktopGain=v;else u.engine->micGain=v;}
    label(id==C_DGAIN?u.dnum:u.mnum,std::to_wstring(v)+L"%");
    if(updateSlider){
        HWND slider=item(id);SendMessageW(slider,TBM_SETPOS,TRUE,v);InvalidateRect(slider,nullptr,FALSE);
    }
    return changed;
}
void finishGainEdit(bool commit,bool focusParent=false){
    HWND editor=u.gainEdit;if(!editor)return;
    int id=u.gainEditId;u.gainEdit=nullptr;u.gainEditId=0; // avoid recursive focus notifications
    int previous=id==C_DGAIN?u.s.audio.desktopGain:u.s.audio.micGain;
    int v=previous;
    if(commit){wchar_t text[16]{};GetWindowTextW(editor,text,16);v=parsedGain(text,previous);}
    HWND number=id==C_DGAIN?u.dnum:u.mnum;
    if(IsWindow(number))ShowWindow(number,SW_SHOW);
    if(IsWindow(editor))DestroyWindow(editor);
    if(commit&&applyGain(id,v,true))save();
    if(focusParent&&IsWindowVisible(u.hwnd))SetFocus(u.hwnd);
    InvalidateRect(u.hwnd,nullptr,FALSE);
}
LRESULT CALLBACK gainEditProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR sid,DWORD_PTR){
    if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,gainEditProc,sid);return DefSubclassProc(h,msg,w,l);}
    if(msg==WM_GETDLGCODE){
        LRESULT flags=DefSubclassProc(h,msg,w,l);
        if(w==VK_RETURN||w==VK_ESCAPE)return flags|DLGC_WANTALLKEYS;
        return flags;
    }
    if(msg==WM_KEYDOWN&&(w==VK_RETURN||w==VK_ESCAPE)){finishGainEdit(w==VK_RETURN,true);return 0;}
    if(msg==WM_CHAR&&(w==VK_RETURN||w==VK_ESCAPE))return 0;
    if(msg==WM_KILLFOCUS){
        LRESULT ret=DefSubclassProc(h,msg,w,l);if(u.gainEdit==h)finishGainEdit(true);return ret;
    }
    return DefSubclassProc(h,msg,w,l);
}
void beginGainEdit(int id){
    if(u.gainEdit&&u.gainEditId==id){SetFocus(u.gainEdit);SendMessageW(u.gainEdit,EM_SETSEL,0,-1);return;}
    finishGainEdit(true);
    HWND number=id==C_DGAIN?u.dnum:u.mnum;
    RECT rect{};if(!GetWindowRect(number,&rect))return;
    MapWindowPoints(nullptr,u.hwnd,reinterpret_cast<POINT*>(&rect),2);
    int v=id==C_DGAIN?u.s.audio.desktopGain:u.s.audio.micGain;
    HWND editor=CreateWindowExW(0,L"EDIT",std::to_wstring(v).c_str(),WS_CHILD|WS_TABSTOP|WS_BORDER|ES_NUMBER|ES_RIGHT|ES_AUTOHSCROLL,
        rect.left-px(3),rect.top-px(2),rect.right-rect.left+px(3),rect.bottom-rect.top+px(4),
        u.hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!editor)return;
    if(!SetWindowSubclass(editor,gainEditProc,1,0)){DestroyWindow(editor);return;}
    u.gainEdit=editor;u.gainEditId=id;
    SendMessageW(editor,WM_SETFONT,reinterpret_cast<WPARAM>(u.smallFont),TRUE);
    SendMessageW(editor,EM_SETLIMITTEXT,3,0);
    if(u.tooltip)SendMessageW(u.tooltip,TTM_POP,0,0);
    ShowWindow(number,SW_HIDE);ShowWindow(editor,SW_SHOW);
    SetFocus(editor);SendMessageW(editor,EM_SETSEL,0,-1);
}
void build(){
    finishGainEdit(true);u.building=true;
    if(u.tooltip){DestroyWindow(u.tooltip);u.tooltip=nullptr;}u.tips.clear();
    for(HWND h:u.normal)DestroyWindow(h);for(HWND h:u.advanced)DestroyWindow(h);
    u.normal.clear();u.advanced.clear();
    for(auto f:{u.font,u.heading,u.smallFont,u.sectionFont})if(f)DeleteObject(f);
    u.font=font(13,FW_NORMAL);u.heading=font(17,FW_SEMIBOLD,true);u.smallFont=font(11,FW_NORMAL);u.sectionFont=font(14,FW_SEMIBOLD);
    u.tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
      CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,u.hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(u.tooltip){SendMessageW(u.tooltip,TTM_SETMAXTIPWIDTH,0,px(320));SendMessageW(u.tooltip,TTM_SETDELAYTIME,TTDT_INITIAL,650);}
    auto head=txt(APP,56,15,266,23);SendMessageW(head,WM_SETFONT,reinterpret_cast<WPARAM>(u.heading),TRUE);
    u.status=smallText(tr(L"已停止",L"Stopped"),66,37,250,15);
    u.detail=smallText(L"",15,50,310,14);
    sectionText(tr(L"桌面音频",L"Desktop audio"),45,76,124,22);
    u.dlabel=metaText(L"",171,79,142,18);
    combo(25,100,290,C_DESK);
    track(43,139,233,C_DGAIN,u.s.audio.desktopGain);u.dnum=metaText(L"",277,146,36,17);
    u.meters[0]=meter(25,171,290);u.meters[1]=meter(25,180,290);
    sectionText(tr(L"麦克风音频",L"Microphone audio"),45,216,140,22);
    u.mlabel=metaText(L"",185,219,128,18);
    combo(25,240,290,C_MIC);
    auto ch=combo(25,278,208,C_CHANNEL);
    add(ch,tr(L"原始立体声",L"Original stereo"));add(ch,tr(L"左声道 → 双声道",L"Left → stereo"));add(ch,tr(L"右声道 → 双声道",L"Right → stereo"));select(ch,u.s.audio.channel);
    button(L"",247,278,68,35,C_MUTE);
    track(43,320,233,C_MGAIN,u.s.audio.micGain);u.mnum=metaText(L"",277,327,36,17);
    u.meters[2]=meter(25,352,290);u.meters[3]=meter(25,361,290);
    sectionText(tr(L"音频输出",L"Audio output"),45,399,145,23);
    u.olabel=metaText(L"",191,403,85,18);
    button(tr(L"刷新设备",L"Refresh devices"),285,396,31,28,C_REFRESH);
    combo(25,423,290,C_OUT);
    u.rateLabel=smallText(tr(L"处理采样率",L"Mixer rate"),25,471,143,17);
    auto rate=combo(171,460,144,C_RATE);add(rate,tr(L"自动",L"Auto"));for(auto s:{L"44.1 kHz",L"48 kHz",L"96 kHz",L"192 kHz"})add(rate,s);
    const int rates[]={0,44100,48000,96000,192000};for(int i=0;i<5;++i)if(rates[i]==u.s.audio.rate)select(rate,i);
    button(L"",15,507,310,28,C_ADV);
    smallText(tr(L"音频处理",L"Audio processing"),19,553,200,17,true);
    smallText(L"v1.1.4",269,553,55,16,true);
    txt(tr(L"目标缓冲区",L"Target buffer"),25,578,184,22,true);
    auto b=combo(218,575,97,C_BUFFER,true);for(auto s:{L"10 ms",L"20 ms",L"40 ms",L"80 ms"})add(b,s);
    const int bufs[]={10,20,40,80};for(int i=0;i<4;++i)if(bufs[i]==u.s.audio.buffer)select(b,i);
    txt(tr(L"桌面音频延迟 (ms)",L"Desktop delay (ms)"),25,609,184,22,true);edit(218,606,97,C_DDELAY,u.s.audio.desktopDelay);
    txt(tr(L"麦克风延迟 (ms)",L"Mic delay (ms)"),25,637,184,22,true);edit(218,634,97,C_MDELAY,u.s.audio.micDelay);
    txt(tr(L"总输出延迟 (ms)",L"Output delay (ms)"),25,665,184,22,true);edit(218,662,97,C_ODELAY,u.s.audio.outputDelay);
    smallText(tr(L"快捷键",L"Hotkey"),19,695,200,15,true);
    checkBox(tr(L"全局麦克风静音快捷键",L"Global mic mute hotkey"),25,709,290,C_HOTEN,u.s.hotEnable);
    auto hk=control(HOTKEY_CLASSW,L"",WS_TABSTOP,25,734,290,23,C_HOTKEY,true,WS_EX_CLIENTEDGE);
    SendMessageW(hk,HKM_SETHOTKEY,u.s.hot,0);
    smallText(tr(L"启动与运行",L"Startup and behavior"),19,761,200,15,true);
    checkBox(tr(L"开机自启",L"Start with Windows"),25,775,140,C_BOOT,u.s.boot);
    checkBox(tr(L"恢复传输状态",L"Restore last state"),171,775,144,C_RESTORE,u.s.restore);
    checkBox(tr(L"断线自动重连",L"Auto reconnect"),25,800,140,C_RECONNECT,u.s.audio.reconnect);
    checkBox(tr(L"异常通知",L"Notifications"),171,800,144,C_NOTIFY,u.s.notify);
    smallText(tr(L"个性化",L"Appearance"),19,829,200,15,true);
    auto theme=combo(25,845,140,C_THEME,true);add(theme,tr(L"跟随系统外观",L"System appearance"));add(theme,tr(L"浅色",L"Light"));add(theme,tr(L"深色",L"Dark"));select(theme,u.s.theme);
    auto lang=combo(171,845,144,C_LANG,true);add(lang,L"简体中文");add(lang,L"English");select(lang,u.s.english?1:0);
    button(tr(L"应用高级设置",L"Apply settings"),15,880,184,30,C_APPLY,true);
    button(tr(L"恢复默认设置",L"Reset settings"),209,880,116,30,C_RESET,true);
    button(L"",15,COMPACT_H-78,310,41,C_RUN);button(tr(L"退出软件",L"Exit"),15,COMPACT_H-33,310,23,C_EXIT);
    tip(item(C_REFRESH),tr(L"刷新音频设备",L"Refresh audio devices"));
    tip(u.dnum,tr(L"双击输入音量（0–150%）",L"Double-click to enter volume (0–150%)"));
    tip(u.mnum,tr(L"双击输入音量（0–150%）",L"Double-click to enter volume (0–150%)"));
    tip(u.meters[0],tr(L"左声道电平",L"Left channel level"));tip(u.meters[1],tr(L"右声道电平",L"Right channel level"));
    tip(u.meters[2],tr(L"左声道电平",L"Left channel level"));tip(u.meters[3],tr(L"右声道电平",L"Right channel level"));
    refreshDevices();label(u.dnum,std::to_wstring(u.s.audio.desktopGain)+L"%");label(u.mnum,std::to_wstring(u.s.audio.micGain)+L"%");
    updateMute();fit();SendMessageW(u.hwnd,WM_CHANGEUISTATE,MAKEWPARAM(UIS_SET,UISF_HIDEFOCUS),0);u.building=false;
}
void updateTrayIcon();
void updateStatus(){
    if(!u.engine)return;
    auto s=u.engine->status();
    const wchar_t* v=tr(L"已停止",L"Stopped");
    switch(s.state){
        case State::Starting:v=tr(L"正在启动",L"Starting");break;
        case State::Running:v=tr(L"音频传输中",L"Transmitting");break;
        case State::Retrying:v=tr(L"正在重连",L"Reconnecting");break;
        case State::Error:v=tr(L"传输失败",L"Error");break;
        default:break;
    }
    label(u.status,v);label(u.detail,s.detail);
    const bool active=s.state==State::Starting||s.state==State::Running||s.state==State::Retrying;
    label(item(C_RUN),active?tr(L"停止音频传输",L"Stop transmission"):tr(L"开始音频传输",L"Start transmission"));
    if(s.state!=u.last){
        if(s.state==State::Retrying||s.state==State::Error)notify(tr(L"音频传输异常",L"Audio transmission failed"),s.detail,true);
        else if(s.state==State::Running&&s.recovered)notify(tr(L"音频传输已恢复",L"Audio transmission restored"),tr(L"设备已重新连接。",L"Audio devices reconnected."));
    }
    u.last=s.state;updateTrayIcon();
    InvalidateRect(u.status,nullptr,TRUE);InvalidateRect(item(C_RUN),nullptr,TRUE);RECT dot{px(55),px(38),px(64),px(48)};InvalidateRect(u.hwnd,&dot,FALSE);
    if(IsWindowVisible(u.hwnd)&&s.state==State::Running)updateFormats();
    if(u.trayAdded){
        auto n=u.tray;n.uFlags=NIF_TIP;
        auto text=std::wstring(APP)+L" — "+v+(u.s.audio.micMuted?tr(L" · 麦克风静音",L" · Mic muted"):L"");
        wcsncpy_s(n.szTip,text.c_str(),_TRUNCATE);Shell_NotifyIconW(NIM_MODIFY,&n);
    }
}
void registerHotkey(){
    if(u.hotRegistered)UnregisterHotKey(u.hwnd,HOTKEY_ID);u.hotRegistered=false;u.hotWarning=false;
    if(!u.s.hotEnable)return;
    UINT mod=MOD_NOREPEAT;BYTE flags=HIBYTE(u.s.hot);BYTE vk=LOBYTE(u.s.hot);
    if(flags&HOTKEYF_CONTROL)mod|=MOD_CONTROL;if(flags&HOTKEYF_SHIFT)mod|=MOD_SHIFT;if(flags&HOTKEYF_ALT)mod|=MOD_ALT;
    if(!vk||!(mod&(MOD_CONTROL|MOD_SHIFT|MOD_ALT))||!RegisterHotKey(u.hwnd,HOTKEY_ID,mod,vk)){
        u.hotWarning=true;auto msg=tr(L"快捷键不可用或已被占用，请选择其他组合。",L"Hotkey unavailable or already in use. Choose another combination.");
        label(u.detail,msg);notify(tr(L"快捷键注册失败",L"Hotkey registration failed"),msg,true);
    }else u.hotRegistered=true;
}
bool start(){
    if(u.s.audio.output.empty()){
        auto msg=tr(L"请先选择 HDMI / 音频输出设备。",L"Select an HDMI / output device first.");
        label(u.detail,msg);notify(tr(L"无法启动传输",L"Cannot start"),msg,true);return false;
    }
    auto d=u.s.audio.desktop.empty()?defaultDevice(eRender):u.s.audio.desktop;
    if(!d.empty()&&d==u.s.audio.output){
        auto msg=tr(L"桌面音频和输出不能是同一个设备。",L"Desktop capture and output must be different.");
        label(u.detail,msg);notify(tr(L"无法启动传输",L"Cannot start"),msg,true);return false;
    }
    u.s.wanted=true;save();u.engine->start(u.s.audio);return true;
}
void restartIfActive(){
    auto state=u.engine->status().state;
    if(state==State::Running||state==State::Starting||state==State::Retrying){
        if(!start()){u.engine->stop();u.s.wanted=false;save();}
    }
}
void hidePanel(){
    if(!IsWindowVisible(u.hwnd)||!u.trayAdded)return;
    finishGainEdit(true);u.lastHidden=GetTickCount();
    KillTimer(u.hwnd,METER_TIMER);if(u.engine)u.engine->meterEnabled=false;
    if(u.tooltip)SendMessageW(u.tooltip,TTM_POP,0,0);ShowWindow(u.hwnd,SW_HIDE);save();
}
void captureAnchor(bool fromTray){
    RECT icon{};NOTIFYICONIDENTIFIER ident{sizeof(ident),u.hwnd,1,{}};
    bool found=u.trayAdded&&SUCCEEDED(Shell_NotifyIconGetRect(&ident,&icon))&&icon.right>icon.left&&icon.bottom>icon.top;
    POINT p{};if(found){p.x=(icon.left+icon.right)/2;p.y=(icon.top+icon.bottom)/2;}
    else if(fromTray)GetCursorPos(&p);
    else {RECT primary{};SystemParametersInfoW(SPI_GETWORKAREA,0,&primary,0);p={primary.right-24,primary.bottom-1};}
    MONITORINFO mi{sizeof(mi)};GetMonitorInfoW(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi);
    u.work={mi.rcWork.left,mi.rcWork.top,mi.rcWork.right,mi.rcWork.bottom};
    u.below=(found?icon.bottom: p.y)<=mi.rcWork.top+8;
    u.anchorX=static_cast<int>(p.x);
    int edge=found?(u.below?icon.bottom:icon.top):p.y;
    u.anchorY=u.below?std::max(edge+px(8),u.work.top+px(8)):std::min(edge-px(8),u.work.bottom-px(8));
    // Reserve space for the full panel before opening so width/position remain fixed.
    int maxDpi=std::min(MulDiv(u.work.bottom-u.work.top-24,96,FULL_H),MulDiv(u.work.right-u.work.left-24,96,PANEL_W));
    int newDpi=std::max(40,std::min(u.systemDpi,maxDpi));
    u.anchorY=u.below?std::min(u.anchorY,u.work.bottom-MulDiv(FULL_H,newDpi,96)):std::max(u.anchorY,u.work.top+MulDiv(FULL_H,newDpi,96));
    u.anchorSet=true;
    if(newDpi!=u.dpi){u.dpi=newDpi;build();}
}
void positionPanel(){
    int w=px(PANEL_W),h=px(u.expanded?FULL_H:COMPACT_H);
    auto p=panelPosition(u.work,u.anchorX,u.anchorY,w,h,u.below);
    SetWindowPos(u.hwnd,HWND_TOPMOST,p.x,p.y,w,h,SWP_NOACTIVATE);
    auto region=CreateRoundRectRgn(0,0,w+1,h+1,px(32),px(32));if(region&&!SetWindowRgn(u.hwnd,region,TRUE))DeleteObject(region);
}
void showPanel(bool fromTray=false){
    if(IsWindowVisible(u.hwnd)){SetForegroundWindow(u.hwnd);return;}
    u.expanded=false;captureAnchor(fromTray);themeRefresh();fit();refreshDevices();updateStatus();
    ShowWindow(u.hwnd,SW_SHOW);SetForegroundWindow(u.hwnd);
    SendMessageW(u.hwnd,WM_CHANGEUISTATE,MAKEWPARAM(UIS_SET,UISF_HIDEFOCUS),0);
    if(u.engine){u.engine->peakDL=0;u.engine->peakDR=0;u.engine->peakML=0;u.engine->peakMR=0;u.engine->meterEnabled=true;}
    for(auto m:u.meters)SendMessageW(m,PBM_SETPOS,0,0);
    SetTimer(u.hwnd,METER_TIMER,100,nullptr);
}
void toggleMic(){
    u.s.audio.micMuted=!u.s.audio.micMuted;updateMute();save();updateStatus();
}
void applyAdvanced(){
    auto& a=u.s.audio;auto old=a;bool oldHot=u.s.hotEnable;WORD oldKey=u.s.hot;
    const int bufs[]={10,20,40,80};int b=selected(C_BUFFER);if(b>=0&&b<4)a.buffer=bufs[b];
    a.desktopDelay=editValue(C_DDELAY,a.desktopDelay);a.micDelay=editValue(C_MDELAY,a.micDelay);a.outputDelay=editValue(C_ODELAY,a.outputDelay);
    a.reconnect=checked(C_RECONNECT);u.s.restore=checked(C_RESTORE);u.s.notify=checked(C_NOTIFY);
    u.s.hotEnable=checked(C_HOTEN);u.s.hot=static_cast<WORD>(SendMessageW(item(C_HOTKEY),HKM_GETHOTKEY,0,0));
    bool newBoot=checked(C_BOOT);
    if(newBoot!=u.s.boot){if(setAutostart(newBoot))u.s.boot=newBoot;else {SendMessageW(item(C_BOOT),BM_SETCHECK,u.s.boot?BST_CHECKED:BST_UNCHECKED,0);notify(tr(L"开机自启设置失败",L"Startup setting failed"),tr(L"无法更新当前用户的启动设置。",L"Could not update the current-user startup setting."),true);}}
    bool newLang=selected(C_LANG)==1;bool changeLang=newLang!=u.s.english;u.s.english=newLang;save();
    if(changeLang){build();positionPanel();}
    if(oldHot!=u.s.hotEnable||oldKey!=u.s.hot)registerHotkey();
    if(old.buffer!=a.buffer||old.desktopDelay!=a.desktopDelay||old.micDelay!=a.micDelay||old.outputDelay!=a.outputDelay||old.reconnect!=a.reconnect)restartIfActive();
    updateStatus();
}
void resetSettings(){
    u.modal=true;int answer=MessageBoxW(u.hwnd,tr(L"停止传输并恢复默认设置？",L"Stop transmission and restore default settings?"),APP,MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2);u.modal=false;
    if(answer!=IDYES)return;
    if(!setAutostart(false)){notify(tr(L"重置失败",L"Reset failed"),tr(L"无法关闭开机自启。",L"Could not disable startup."),true);return;}
    u.engine->stop();bool english=u.s.english;u.s=Settings{};u.s.english=english;save();themeRefresh();build();registerHotkey();updateStatus();
}
UINT taskbarCreated=0;
HICON makeIcon(int state){
    // Small native tray icon; no external assets or runtime renderer.
    BITMAPV5HEADER b{};b.bV5Size=sizeof(b);b.bV5Width=32;b.bV5Height=-32;b.bV5Planes=1;b.bV5BitCount=32;b.bV5Compression=BI_BITFIELDS;
    b.bV5RedMask=0x00ff0000;b.bV5GreenMask=0x0000ff00;b.bV5BlueMask=0x000000ff;b.bV5AlphaMask=0xff000000;
    void* bits=nullptr;HDC dc=GetDC(nullptr);HBITMAP color=CreateDIBSection(dc,reinterpret_cast<BITMAPINFO*>(&b),DIB_RGB_COLORS,&bits,nullptr,0);ReleaseDC(nullptr,dc);
    if(!color||!bits){if(color)DeleteObject(color);return nullptr;}
    auto* p=static_cast<uint32_t*>(bits);std::fill_n(p,1024,0u);
    for(int y=2;y<30;++y)for(int x=2;x<30;++x){int dx=std::max({6-x,x-25,0}),dy=std::max({6-y,y-25,0});if(dx*dx+dy*dy<=16)p[y*32+x]=state==2?0xffd94747:state==1?0xff2378e8:0xff999ba3;}
    const int heights[]={9,17,23,14,8};
    for(int i=0;i<5;++i)for(int y=16-heights[i]/2;y<16+(heights[i]+1)/2;++y)for(int x=6+i*4;x<8+i*4;++x)p[y*32+x]=0xffffffff;
    BYTE mask[128]{};HBITMAP mono=CreateBitmap(32,32,1,1,mask);ICONINFO info{TRUE,0,0,mono,color};auto icon=CreateIconIndirect(&info);DeleteObject(color);DeleteObject(mono);return icon;
}
HICON normalIcon=nullptr,mutedIcon=nullptr,stoppedIcon=nullptr;
int iconState(){return u.last==State::Running?(u.s.audio.micMuted?2:1):0;}
HICON iconFor(int s){return s==2?mutedIcon:s==1?normalIcon:stoppedIcon;}
void addTray(){
    u.tray={};u.tray.cbSize=sizeof(u.tray);u.tray.hWnd=u.hwnd;u.tray.uID=1;u.tray.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;u.tray.uCallbackMessage=WM_TRAY;
    u.tray.hIcon=iconFor(iconState());if(!u.tray.hIcon)u.tray.hIcon=LoadIconW(nullptr,IDI_APPLICATION);
    wcsncpy_s(u.tray.szTip,APP,_TRUNCATE);u.trayAdded=Shell_NotifyIconW(NIM_ADD,&u.tray)!=FALSE;u.trayState=iconState();
}
void updateTrayIcon(){int state=iconState();if(!u.trayAdded||u.trayState==state)return;auto n=u.tray;n.uFlags=NIF_ICON;n.hIcon=iconFor(state);if(n.hIcon&&Shell_NotifyIconW(NIM_MODIFY,&n))u.trayState=state;}
LRESULT CALLBACK wndProc(HWND h,UINT m,WPARAM w,LPARAM l){
    if(m==taskbarCreated&&taskbarCreated){addTray();updateStatus();return 0;}
    switch(m){
        case WM_CREATE:u.hwnd=h;return 0;
        case WM_CHANGEUISTATE:
            if(LOWORD(w)==UIS_CLEAR&&(HIWORD(w)&UISF_HIDEFOCUS)){
                const WORD remaining=static_cast<WORD>(HIWORD(w)&~UISF_HIDEFOCUS);
                if(!remaining)return 0;
                return DefWindowProcW(h,m,MAKEWPARAM(UIS_CLEAR,remaining),l);
            }
            break;
        case WM_LBUTTONDOWN:if(u.gainEdit)finishGainEdit(true,true);return 0;
        case WM_ERASEBKGND:return 1;
        case WM_PAINT:{PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);if(u.bgBrush)drawPanel(dc);EndPaint(h,&ps);return 0;}
        case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:{
            auto dc=reinterpret_cast<HDC>(w);auto child=reinterpret_cast<HWND>(l);bool inside=onCard(child);
            SetBkMode(dc,OPAQUE);SetBkColor(dc,inside?card():bg());
            COLORREF color=ink();
            if(child==u.status)color=u.last==State::Running?green():u.last==State::Error?red():secondary();
            else if(child==u.detail||child==u.dlabel||child==u.mlabel||child==u.olabel||child==u.rateLabel||child==u.dnum||child==u.mnum)color=secondary();
            SetTextColor(dc,color);return reinterpret_cast<LRESULT>(inside?u.cardBrush:u.bgBrush);
        }
        case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX:{auto dc=reinterpret_cast<HDC>(w);SetBkColor(dc,field());SetTextColor(dc,ink());return reinterpret_cast<LRESULT>(u.fieldBrush);}
        case WM_MEASUREITEM:{auto m=reinterpret_cast<MEASUREITEMSTRUCT*>(l);if(m->CtlType==ODT_COMBOBOX){m->itemHeight=px(21);return TRUE;}break;}
        case WM_DRAWITEM:{
            auto d=reinterpret_cast<DRAWITEMSTRUCT*>(l);auto dc=d->hDC;RECT r=d->rcItem;
            if(d->CtlType==ODT_BUTTON){
                bool main=d->CtlID==C_RUN, muted=d->CtlID==C_MUTE&&u.s.audio.micMuted;
                bool active=u.last==State::Running||u.last==State::Starting||u.last==State::Retrying;
                bool primary=main||d->CtlID==C_APPLY;
                bool flat=d->CtlID==C_ADV||d->CtlID==C_EXIT||d->CtlID==C_REFRESH;
                FillRect(dc,&r,onCard(d->hwndItem)?u.cardBrush:u.bgBrush);
                COLORREF back=primary?accent():muted?red():field();
                if(d->itemState&ODS_SELECTED)back=primary?RGB(22,95,190):muted?RGB(156,40,45):u.dark?RGB(85,85,90):RGB(210,210,220);
                if(!flat||(d->itemState&ODS_SELECTED))rounded(dc,r,back,px(main?18:10));
                wchar_t text[256]{};GetWindowTextW(d->hwndItem,text,256);
                SetBkMode(dc,TRANSPARENT);SetTextColor(dc,(primary||muted)?RGB(255,255,255):flat?secondary():ink());
                HGDIOBJ old=SelectObject(dc,main?u.sectionFont:(d->CtlID==C_EXIT?u.smallFont:u.font));
                if(d->CtlID==C_REFRESH){glyph(dc,(r.right-r.left-px(16))/2,(r.bottom-r.top-px(16))/2,4,secondary());}
                else if(main){
                    SIZE sz{};GetTextExtentPoint32W(dc,text,lstrlenW(text),&sz);int group=sz.cx+px(20),start=(r.right-r.left-group)/2;
                    glyph(dc,start,(r.bottom-r.top-px(16))/2,active?5:6,RGB(255,255,255));
                    RECT trc=r;trc.left=start+px(19);trc.right=trc.left+sz.cx+px(2);DrawTextW(dc,text,-1,&trc,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
                }else if(d->CtlID==C_MUTE&&!muted){
                    SIZE sz{};GetTextExtentPoint32W(dc,text,lstrlenW(text),&sz);int start=(r.right-r.left-sz.cx-px(17))/2;
                    glyph(dc,start,(r.bottom-r.top-px(16))/2,7,ink());RECT trc=r;trc.left=start+px(16);DrawTextW(dc,text,-1,&trc,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
                }else DrawTextW(dc,text,-1,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS);
                SelectObject(dc,old);
                return TRUE;
            }
            if(d->CtlType==ODT_COMBOBOX){
                bool sel=(d->itemState&ODS_SELECTED)&&!(d->itemState&ODS_COMBOBOXEDIT);
                fill(dc,r,sel?accent():field());SetBkMode(dc,TRANSPARENT);SetTextColor(dc,sel?RGB(255,255,255):ink());
                if(d->itemID!=static_cast<UINT>(-1)){
                    int n=static_cast<int>(SendMessageW(d->hwndItem,CB_GETLBTEXTLEN,d->itemID,0));
                    if(n>=0&&n<32768){std::wstring t(static_cast<size_t>(n)+1,L'\0');SendMessageW(d->hwndItem,CB_GETLBTEXT,d->itemID,reinterpret_cast<LPARAM>(t.data()));r.left+=px(5);r.right-=px(4);DrawTextW(dc,t.c_str(),n,&r,DT_LEFT|DT_SINGLELINE|DT_VCENTER|DT_END_ELLIPSIS);}
                }
                return TRUE;
            }break;}
        case WM_SETTINGCHANGE:case WM_THEMECHANGED:if(u.s.theme==0&&IsWindowVisible(h)&&u.dark!=systemDark())themeRefresh();return 0;
        case WM_TRAY:{UINT ev=LOWORD(l);if(ev==WM_LBUTTONUP||ev==WM_RBUTTONUP||ev==WM_KEYUP){
            if(IsWindowVisible(h))hidePanel();else if(GetTickCount()-u.lastHidden>250)showPanel(true);}return 0;}
        case WM_SHOW_PANEL:showPanel();return 0;
        case WM_CLOSE:if(u.trayAdded)hidePanel();else DestroyWindow(h);return 0;
        case WM_ACTIVATE:if(LOWORD(w)==WA_INACTIVE&&!u.building&&!u.exiting&&!u.modal&&u.trayAdded)hidePanel();return 0;
        case WM_HOTKEY:if(w==HOTKEY_ID){toggleMic();updateTrayIcon();}return 0;
        case WM_ENGINE_STATUS:updateStatus();return 0;
        case WM_TIMER:if(w==METER_TIMER&&u.engine){
            std::atomic<float>* p[]={&u.engine->peakDL,&u.engine->peakDR,&u.engine->peakML,&u.engine->peakMR};
            for(int i=0;i<4;++i){float x=p[i]->exchange(0);int v=static_cast<int>(std::clamp(x,0.f,1.f)*100);if(v!=SendMessageW(u.meters[i],PBM_GETPOS,0,0))SendMessageW(u.meters[i],PBM_SETPOS,v,0);}
            return 0;}break;
        case WM_HSCROLL:if(!u.building&&u.engine){
            HWND c=reinterpret_cast<HWND>(l);int id=GetDlgCtrlID(c);int v=static_cast<int>(SendMessageW(c,TBM_GETPOS,0,0));InvalidateRect(c,nullptr,FALSE);
            if(id==C_DGAIN||id==C_MGAIN)applyGain(id,v,false);
            if(LOWORD(w)==TB_ENDTRACK)save();return 0;}break;
        case WM_COMMAND:if(!u.building&&u.engine){
            const int id=LOWORD(w),code=HIWORD(w);
            HWND sender=reinterpret_cast<HWND>(l);
            if(sender==u.dnum||sender==u.mnum){
                if(code==STN_DBLCLK)beginGainEdit(sender==u.dnum?C_DGAIN:C_MGAIN);
                else if(code==STN_CLICKED&&u.gainEdit)finishGainEdit(true);
                return 0;
            }
            if(id==0&&code==STN_CLICKED&&sender!=u.gainEdit&&u.gainEdit){finishGainEdit(true);return 0;}
            if(code==CBN_SELCHANGE){
                InvalidateRect(item(id),nullptr,FALSE);
                if(id==C_THEME){u.s.theme=std::max(0,selected(C_THEME));save();themeRefresh();return 0;}
                auto before=u.s.audio;auto get=[](const std::vector<Entry>& e,int n){return n>=0&&n<static_cast<int>(e.size())?e[n].id:std::wstring();};
                if(id==C_DESK)u.s.audio.desktop=get(u.desks,selected(id));
                else if(id==C_MIC)u.s.audio.mic=get(u.mics,selected(id));
                else if(id==C_OUT)u.s.audio.output=get(u.outs,selected(id));
                else if(id==C_CHANNEL)u.s.audio.channel=std::max(0,selected(id));
                else if(id==C_RATE){const int rates[]={0,44100,48000,96000,192000};int i=selected(id);if(i>=0&&i<5)u.s.audio.rate=rates[i];}
                else return 0;
                updateFormats();save();if(before.desktop!=u.s.audio.desktop||before.mic!=u.s.audio.mic||before.output!=u.s.audio.output||before.channel!=u.s.audio.channel||before.rate!=u.s.audio.rate)restartIfActive();return 0;
            }
            if(code==BN_CLICKED){
                if(id==C_RUN){auto s=u.engine->status().state;if(s==State::Running||s==State::Starting||s==State::Retrying){u.s.wanted=false;u.engine->stop();save();}else start();return 0;}
                if(id==C_MUTE){toggleMic();updateTrayIcon();return 0;}
                if(id==C_ADV){u.expanded=!u.expanded;fit();return 0;}
                if(id==C_REFRESH){refreshDevices();return 0;}
                if(id==C_APPLY){applyAdvanced();return 0;}
                if(id==C_RESET){resetSettings();return 0;}
                if(id==C_EXIT){DestroyWindow(h);return 0;}
            }
        }break;
        case WM_QUERYENDSESSION:save();return TRUE;
        case WM_ENDSESSION:if(w)DestroyWindow(h);return 0;
        case WM_DESTROY:
            u.exiting=true;finishGainEdit(true);if(u.tooltip){DestroyWindow(u.tooltip);u.tooltip=nullptr;}save();KillTimer(h,METER_TIMER);if(u.hotRegistered)UnregisterHotKey(h,HOTKEY_ID);
            u.engine.reset();if(u.trayAdded)Shell_NotifyIconW(NIM_DELETE,&u.tray);u.trayAdded=false;
            PostQuitMessage(0);return 0;
        default:break;
    }
    return DefWindowProcW(h,m,w,l);
}
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,PWSTR cmd,int){
    SetProcessDPIAware();
    HANDLE mutex=CreateMutexW(nullptr,FALSE,L"Local\\DualPC-Audio-Bridge-v1");
    if(!mutex)return 1;
    if(GetLastError()==ERROR_ALREADY_EXISTS){HWND other=FindWindowW(L"DualPCBridgePanel",nullptr);if(other)PostMessageW(other,WM_SHOW_PANEL,0,0);CloseHandle(mutex);return 0;}
    const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    if(FAILED(com)){MessageBoxW(nullptr,L"Cannot initialize Windows audio support.",APP,MB_ICONERROR);CloseHandle(mutex);return 1;}
    INITCOMMONCONTROLSEX cc{sizeof(cc),ICC_BAR_CLASSES|ICC_PROGRESS_CLASS|ICC_HOTKEY_CLASS|ICC_WIN95_CLASSES};InitCommonControlsEx(&cc);
    if(!setupConfig()){MessageBoxW(nullptr,L"Cannot open Local AppData settings. The legacy INI (if present) has been left untouched.",APP,MB_ICONERROR);CoUninitialize();CloseHandle(mutex);return 1;}
    load();if(u.s.boot&&!setAutostart(true))u.s.boot=false;
    HDC dc=GetDC(nullptr);u.systemDpi=GetDeviceCaps(dc,LOGPIXELSX);ReleaseDC(nullptr,dc);if(u.systemDpi<=0)u.systemDpi=96;u.dpi=u.systemDpi;
    WNDCLASSEXW cls{sizeof(cls)};cls.style=CS_DROPSHADOW;cls.lpfnWndProc=wndProc;cls.hInstance=instance;cls.hIcon=LoadIconW(instance,MAKEINTRESOURCEW(101));cls.hIconSm=cls.hIcon;cls.hCursor=LoadCursorW(nullptr,IDC_ARROW);cls.hbrBackground=nullptr;cls.lpszClassName=L"DualPCBridgePanel";
    if(!RegisterClassExW(&cls)){CoUninitialize();CloseHandle(mutex);return 1;}
    taskbarCreated=RegisterWindowMessageW(L"TaskbarCreated");
    HWND h=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_TOPMOST,L"DualPCBridgePanel",APP,WS_POPUP|WS_CLIPCHILDREN,0,0,px(PANEL_W),px(COMPACT_H),nullptr,nullptr,instance,nullptr);
    if(!h){CoUninitialize();CloseHandle(mutex);return 1;}
    u.engine=std::make_unique<Engine>(h);themeRefresh();normalIcon=makeIcon(1);mutedIcon=makeIcon(2);stoppedIcon=makeIcon(0);addTray();build();registerHotkey();
    bool autoStart=cmd&&wcsstr(cmd,L"--autostart");
    if(!autoStart||!u.trayAdded||u.s.audio.output.empty())showPanel();
    if(u.s.restore&&u.s.wanted)start();else updateStatus();
    MSG msg{};while(GetMessageW(&msg,nullptr,0,0)>0){if(!IsDialogMessageW(h,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}}
    for(auto f:{u.font,u.heading,u.smallFont,u.sectionFont})if(f)DeleteObject(f);for(auto b:{u.bgBrush,u.cardBrush,u.fieldBrush})if(b)DeleteObject(b);for(auto i:{normalIcon,mutedIcon,stoppedIcon})if(i)DestroyIcon(i);
    CoUninitialize();CloseHandle(mutex);return static_cast<int>(msg.wParam);
}
