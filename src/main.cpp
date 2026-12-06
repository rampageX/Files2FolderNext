#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <ole2.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shellapi.h>
#include <commctrl.h>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <deque>
#include <algorithm>
#include <stdexcept>
#include <utility>
#include <new>
#include <cwchar>
#include "resource.h"
#include "theme.h"

using S = std::wstring;
using Paths = std::vector<S>;
static const wchar_t* Title = L"Files 2 Folder Next";
static const wchar_t* SettingsKey = L"Software\\Files2FolderNext";
static const wchar_t* ClassId = L"{A7FC457A-9421-4E20-97DA-BCE923F38021}";
static const CLSID DropClsid = {0xa7fc457a,0x9421,0x4e20,{0x97,0xda,0xbc,0xe9,0x23,0xf3,0x80,0x21}};
static const wchar_t* VerbKey = L"Software\\Classes\\AllFilesystemObjects\\shell\\Files2FolderNext";
static HINSTANCE instance;
static bool quiet = false;
struct Failure { S text; };
[[noreturn]] static void fail(S s) { throw Failure{std::move(s)}; }
static S errorText(DWORD e) {
    wchar_t* p = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER|FORMAT_MESSAGE_FROM_SYSTEM|FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr,e,0,reinterpret_cast<LPWSTR>(&p),0,nullptr);
    S s = n ? S(p,n) : L"Windows error " + std::to_wstring(e);
    if(p) LocalFree(p);
    while(!s.empty() && (s.back()==L'\r'||s.back()==L'\n')) s.pop_back();
    return s + L" (" + std::to_wstring(e) + L")";
}
static void showError(HWND owner,const S& s,UINT flags);
static void inform(const S& s, UINT flags=MB_ICONERROR) {
    if(!quiet){if(flags==MB_ICONERROR||flags==MB_ICONWARNING)showError(nullptr,s,flags);
        else MessageBoxW(nullptr,s.c_str(),Title,MB_OK|flags|MB_SETFOREGROUND);}
}
static bool starts(const S& s,const S& p){return s.compare(0,p.size(),p)==0;}
static S display(const S& p) {
    if(starts(p,L"\\\\?\\UNC\\")) return L"\\\\"+p.substr(8);
    if(starts(p,L"\\\\?\\")) return p.substr(4);
    return p;
}
struct Less { bool operator()(const S& a,const S& b) const {
    return CompareStringOrdinal(a.c_str(),-1,b.c_str(),-1,TRUE)==CSTR_LESS_THAN;
}};
static bool same(const S& a,const S& b){return !Less{}(a,b)&&!Less{}(b,a);}
static S basename(const S& s){auto i=s.find_last_of(L'\\'); return i==S::npos?s:s.substr(i+1);}
static S parent(const S& s){auto i=s.find_last_of(L'\\'); return i==S::npos?S():s.substr(0,i==6&&starts(s,L"\\\\?\\")?i+1:i);}
static S join(const S& p,const S& n){return p+(p.empty()||p.back()!=L'\\'?L"\\":L"")+n;}
static S modulePath(){std::vector<wchar_t> buf(32768); DWORD n=GetModuleFileNameW(nullptr,buf.data(),DWORD(buf.size())); if(!n||n>=buf.size())fail(L"Cannot locate executable.");return S(buf.data(),n);}
static S fullPath(S p) {
    std::replace(p.begin(),p.end(),L'/',L'\\');
    if(starts(p,L"\\\\.\\")) fail(L"Device paths are not supported.");
    if(starts(p,L"\\\\?\\")) {
        if(!starts(p,L"\\\\?\\UNC\\") && !(p.size()>=7&&p[5]==L':'&&p[6]==L'\\')) fail(L"Unsupported extended path.");
    } else {
        DWORD n=GetFullPathNameW(p.c_str(),0,nullptr,nullptr); if(!n)fail(L"Invalid path: "+p);
        std::vector<wchar_t>b(n); DWORD r=GetFullPathNameW(p.c_str(),n,b.data(),nullptr); if(!r||r>=n)fail(L"Invalid path: "+p);
        p=S(b.data(),r);
        if(starts(p,L"\\\\")) p=L"\\\\?\\UNC\\"+p.substr(2);
        else p=L"\\\\?\\"+p;
    }
    while(!p.empty()&&p.back()==L'\\')p.pop_back();
    if(starts(p,L"\\\\?\\UNC\\")) {
        auto a=p.find(L'\\',8); if(a==S::npos||p.find(L'\\',a+1)==S::npos)fail(L"Network share roots cannot be moved.");
    } else if(p.size()<=6)fail(L"Drive roots cannot be moved.");
    if(p.find(L":",starts(p,L"\\\\?\\UNC\\")?8:6)!=S::npos)fail(L"Alternate data streams are not supported.");
    // Extended paths are not normalized by Win32. Reject traversal components.
    size_t a=starts(p,L"\\\\?\\UNC\\")?8:7;
    while(a<p.size()){auto b=p.find(L'\\',a);S n=p.substr(a,b==S::npos?S::npos:b-a);if(n.empty()||n==L"."||n==L"..")fail(L"Invalid path component.");if(b==S::npos)break;a=b+1;}
    return p;
}
static DWORD attributes(const S& p){return GetFileAttributesW(p.c_str());}
static bool missing(DWORD e){return e==ERROR_FILE_NOT_FOUND||e==ERROR_PATH_NOT_FOUND;}
static S stem(const S& n){auto i=n.find_last_of(L'.');return i==S::npos||i==0?n:n.substr(0,i);}
static S extension(const S& n){auto i=n.find_last_of(L'.');return i==S::npos||i==0||i+1==n.size()?L"No extension":n.substr(i+1);}
static bool validName(const S& n) {
    if(n.empty()||n.size()>255||n==L"."||n==L".."||n.back()==L'.'||n.back()==L' ')return false;
    for(wchar_t c:n)if(c<32||wcschr(L"<>:\"/\\|?*",c))return false;
    S d=n.substr(0,n.find(L'.')); while(!d.empty()&&d.back()==L' ')d.pop_back();
    for(auto x:{L"CON",L"PRN",L"AUX",L"NUL",L"CONIN$",L"CONOUT$"})if(same(d,x))return false;
    if(d.size()==4&&(same(d.substr(0,3),L"COM")||same(d.substr(0,3),L"LPT"))&&wcschr(L"123456789\u00b9\u00b2\u00b3",d[3]))return false;
    return true;
}
static S derived(S s){while(!s.empty()&&(s.back()==L'.'||s.back()==L' '))s.pop_back();if(s.empty())s=L"Folder";if(!validName(s)) {s+=L"~";if(!validName(s))fail(L"Cannot derive a valid folder name: "+s);}return s;}
static S iniPath(){return join(parent(modulePath()),L"config.ini");}
static S ini(const wchar_t* key,const wchar_t* def){std::vector<wchar_t>b(32768);S p=iniPath();DWORD n=GetPrivateProfileStringW(L"Settings",key,def,b.data(),DWORD(b.size()),p.c_str());return S(b.data(),n);}
static bool iniFlag(const wchar_t* k){return ini(k,L"0")==L"1";}
static std::vector<S> codepoints(const S& s){std::vector<S> out;for(size_t i=0;i<s.size();){size_t n=1;if(s[i]>=0xd800&&s[i]<=0xdbff&&i+1<s.size()&&s[i+1]>=0xdc00&&s[i+1]<=0xdfff)n=2;out.push_back(s.substr(i,n));i+=n;}return out;}
static S transformSingle(const S& n) {
    if(attributes(iniPath())==INVALID_FILE_ATTRIBUTES)return n;
    bool remove=iniFlag(L"Remove_Chars"),replace=iniFlag(L"Replace_Chars");if(!remove&&!replace)return n;
    auto rem=codepoints(remove?ini(L"Chars_To_Remove",L"!@#$%^&()"):L"");auto rep=codepoints(replace?ini(L"Chars_To_Replace",L"-_"):L"");S out;
    for(auto& c:codepoints(n)){if(std::find(rem.begin(),rem.end(),c)!=rem.end())continue;if(std::find(rep.begin(),rep.end(),c)!=rep.end())out+=L' ';else out+=c;}return out;
}
static S getSetting(const wchar_t* name,const S& def){DWORD t=0,n=0; if(RegGetValueW(HKEY_CURRENT_USER,SettingsKey,name,RRF_RT_REG_SZ,&t,nullptr,&n)!=ERROR_SUCCESS||!n||n>65536)return def;std::vector<wchar_t>b(n/sizeof(wchar_t)+1);if(RegGetValueW(HKEY_CURRENT_USER,SettingsKey,name,RRF_RT_REG_SZ,&t,b.data(),&n)!=ERROR_SUCCESS)return def;return S(b.data());}
static void setReg(const S& key,const wchar_t* name,const S& value){HKEY h=nullptr;LONG r=RegCreateKeyExW(HKEY_CURRENT_USER,key.c_str(),0,nullptr,0,KEY_SET_VALUE,nullptr,&h,nullptr);if(r!=ERROR_SUCCESS)fail(L"Registry: "+errorText(r));r=RegSetValueExW(h,name,0,REG_SZ,reinterpret_cast<const BYTE*>(value.c_str()),DWORD((value.size()+1)*sizeof(wchar_t)));RegCloseKey(h);if(r!=ERROR_SUCCESS)fail(L"Registry: "+errorText(r));}
static void removeReg(const S& key){LONG r=RegDeleteTreeW(HKEY_CURRENT_USER,key.c_str());if(r!=ERROR_SUCCESS&&r!=ERROR_FILE_NOT_FOUND&&r!=ERROR_PATH_NOT_FOUND)fail(L"Registry: "+errorText(r));}
static bool registered(){return getSetting(L"RegisteredPath",L"")==modulePath();}
static void registration(bool install){
    S cls=S(L"Software\\Classes\\CLSID\\")+ClassId;
    if(install){S p=modulePath();setReg(cls,nullptr,Title);setReg(cls+L"\\LocalServer32",nullptr,L"\""+p+L"\"");setReg(cls+L"\\LocalServer32",L"ServerExecutable",p);setReg(VerbKey,nullptr,L"Files 2 Folder Next");setReg(VerbKey,L"MUIVerb",L"Files 2 Folder Next");setReg(VerbKey,L"MultiSelectModel",L"Player");setReg(VerbKey,L"Icon",L"\""+p+L"\",0");setReg(S(VerbKey)+L"\\DropTarget",L"Clsid",ClassId);setReg(SettingsKey,L"RegisteredPath",p);}
    else{removeReg(VerbKey);removeReg(cls);HKEY h=nullptr;if(RegOpenKeyExW(HKEY_CURRENT_USER,SettingsKey,0,KEY_SET_VALUE,&h)==ERROR_SUCCESS){RegDeleteValueW(h,L"RegisteredPath");RegCloseKey(h);}}
    SHChangeNotify(SHCNE_ASSOCCHANGED,SHCNF_IDLIST,nullptr,nullptr);
}

enum Mode{Custom=0,Each=1,Ext=2,Date=3};
struct Options{Mode mode=Custom;S name,format=L"yyyy-MM-dd_HH-mm-ss";};
static S dateName(const S& fmt){SYSTEMTIME t{};GetLocalTime(&t);S out;struct Token{const wchar_t* key;unsigned value;int width;};Token tokens[]={{L"yyyy",t.wYear,4},{L"yy",unsigned(t.wYear%100),2},{L"MM",t.wMonth,2},{L"dd",t.wDay,2},{L"HH",t.wHour,2},{L"mm",t.wMinute,2},{L"ss",t.wSecond,2},{L"M",t.wMonth,1},{L"d",t.wDay,1},{L"H",t.wHour,1},{L"m",t.wMinute,1},{L"s",t.wSecond,1}};bool quoted=false;for(size_t i=0;i<fmt.size();){if(fmt[i]==L'\''){if(i+1<fmt.size()&&fmt[i+1]==L'\''){out+=L'\'';i+=2;}else{quoted=!quoted;++i;}continue;}bool matched=false;if(!quoted)for(auto& tok:tokens){size_t n=wcslen(tok.key);if(fmt.compare(i,n,tok.key)==0){S v=std::to_wstring(tok.value);if(v.size()<size_t(tok.width))v.insert(0,size_t(tok.width)-v.size(),L'0');out+=v;i+=n;matched=true;break;}}if(!matched)out+=fmt[i++];}if(quoted)fail(L"Unclosed date format quote.");return out;}
struct Item{S path,leaf,base;bool dir;};
static std::vector<Item> inspect(const Paths& paths){if(paths.empty())fail(L"No files or folders selected.");std::vector<Item> items;std::set<S,Less> seen;S common;for(auto& raw:paths){S p=fullPath(raw);auto ins=seen.insert(p);if(!ins.second){if(*ins.first!=p)fail(L"Case-ambiguous selection. Nothing moved.");continue;}DWORD a=attributes(p);if(a==INVALID_FILE_ATTRIBUTES){DWORD e=GetLastError();fail(L"Cannot access:\n"+display(p)+L"\n"+errorText(e));}S b=parent(p);if(common.empty())common=b;else if(!same(common,b))fail(L"Select items from the same folder. Mixed-location selections are not moved.");items.push_back({p,basename(p),b,(a&FILE_ATTRIBUTE_DIRECTORY)!=0});}return items;}
struct Job{S source,folder,target;};
static std::vector<Job> plan(const std::vector<Item>& items,const Options& o,bool single){
    std::vector<Job> jobs;std::set<S,Less> sources,targets;std::map<S,S,Less> folders;
    for(auto& i:items)sources.insert(i.path);
    S commonName;if(!single){if(o.mode==Custom)commonName=o.name;else if(o.mode==Date)commonName=dateName(o.format);if((o.mode==Custom||o.mode==Date)&&!validName(commonName))fail(L"Invalid folder name: "+commonName);}
    for(auto& i:items){S n;if(single){n=derived(transformSingle(i.dir?i.leaf:stem(i.leaf)));if(i.dir||same(n,i.leaf))n+=L"~";}
        else if(o.mode==Each){if(i.dir)fail(L"Individual mode accepts files only.");n=derived(stem(i.leaf));if(same(n,i.leaf))n+=L"~";}
        else if(o.mode==Ext){if(i.dir)fail(L"Extension mode accepts files only.");n=derived(extension(i.leaf));if(same(n,i.leaf))n+=L"~";}
        else n=commonName;
        if(!validName(n))fail(L"Invalid derived folder name: "+n);
        S folder=join(i.base,n);auto ins=folders.emplace(folder,folder);folder=ins.first->second;S target=join(folder,i.leaf);
        if(sources.count(folder))fail(L"Destination folder is also selected:\n"+display(folder));
        if(!targets.insert(target).second)fail(L"Multiple selected items would use the same destination:\n"+display(target));
        jobs.push_back({i.path,folder,target});
    }
    for(auto& f:folders){DWORD a=attributes(f.first);if(a==INVALID_FILE_ATTRIBUTES){DWORD e=GetLastError();if(!missing(e))fail(L"Cannot access destination:\n"+display(f.first)+L"\n"+errorText(e));}else if(!(a&FILE_ATTRIBUTE_DIRECTORY)||(a&FILE_ATTRIBUTE_REPARSE_POINT))fail(L"Destination is not an ordinary folder:\n"+display(f.first));}
    for(auto& j:jobs){DWORD a=attributes(j.target);if(a!=INVALID_FILE_ATTRIBUTES)fail(L"Destination already exists. Nothing moved:\n"+display(j.target));DWORD e=GetLastError();if(!missing(e))fail(L"Cannot check destination:\n"+display(j.target)+L"\n"+errorText(e));}
    return jobs;
}
static void execute(const std::vector<Job>& jobs){std::set<S,Less> created,ready;size_t moved=0;S errors;size_t failed=0;for(auto& j:jobs){if(!ready.count(j.folder)){if(CreateDirectoryW(j.folder.c_str(),nullptr)){created.insert(j.folder);ready.insert(j.folder);}else{DWORD e=GetLastError();DWORD a=attributes(j.folder);if(e==ERROR_ALREADY_EXISTS&&a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT))ready.insert(j.folder);else{++failed;if(failed<=8)errors+=L"\n"+display(j.source)+L"\n  "+errorText(e)+L"\n";continue;}}}
        DWORD a=attributes(j.folder);if(a==INVALID_FILE_ATTRIBUTES||!(a&FILE_ATTRIBUTE_DIRECTORY)||(a&FILE_ATTRIBUTE_REPARSE_POINT)){++failed;if(failed<=8)errors+=L"\nDestination changed: "+display(j.folder)+L"\n";continue;}
        // No REPLACE_EXISTING, no COPY_ALLOWED: never overwrite or silently copy across volumes.
        if(MoveFileExW(j.source.c_str(),j.target.c_str(),0)){++moved;}
        else{DWORD e=GetLastError();++failed;if(failed<=8)errors+=L"\n"+display(j.source)+L"\n  "+errorText(e)+L"\n";}
    }for(auto& d:created)RemoveDirectoryW(d.c_str()); // only empty folders can be removed
    if(!jobs.empty()) {S b=display(parent(jobs.front().source));SHChangeNotify(SHCNE_UPDATEDIR,SHCNF_PATHW,b.c_str(),nullptr);}
    if(failed)fail(L"Moved: "+std::to_wstring(moved)+L" / "+std::to_wstring(jobs.size())+L"\nFailed: "+std::to_wstring(failed)+L"\nUnmoved items were not deleted.\n"+errors+(failed>8?L"\nAdditional failures omitted.":L""));
}
struct DialogData{Options opt;const std::vector<Item>* items;std::vector<Job> jobs;bool initializing=true;DialogTheme theme;};
static S controlText(HWND h,int id){HWND c=GetDlgItem(h,id);int n=GetWindowTextLengthW(c);std::vector<wchar_t>b(size_t(n)+1);GetWindowTextW(c,b.data(),n+1);return S(b.data());}
static void selectMode(HWND h,Mode mode){int ids[]={IDC_CUSTOM,IDC_EACH,IDC_EXT,IDC_DATE};for(int id:ids)SendDlgItemMessageW(h,id,BM_SETCHECK,id==ids[mode]?BST_CHECKED:BST_UNCHECKED,0);}
static Mode selectedMode(HWND h){if(IsDlgButtonChecked(h,IDC_EACH)==BST_CHECKED)return Each;if(IsDlgButtonChecked(h,IDC_EXT)==BST_CHECKED)return Ext;if(IsDlgButtonChecked(h,IDC_DATE)==BST_CHECKED)return Date;return Custom;}
static void setWindowIcons(HWND h){
    HICON small=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_APP),IMAGE_ICON,GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    HICON large=static_cast<HICON>(LoadImageW(instance,MAKEINTRESOURCEW(IDI_APP),IMAGE_ICON,GetSystemMetrics(SM_CXICON),GetSystemMetrics(SM_CYICON),LR_SHARED));
    if(small)SendMessageW(h,WM_SETICON,ICON_SMALL,reinterpret_cast<LPARAM>(small));
    if(large)SendMessageW(h,WM_SETICON,ICON_BIG,reinterpret_cast<LPARAM>(large));
}
struct ErrorData{const S& text;UINT flags;DialogTheme theme;};
// Size the borderless native text area to the wrapped lines; keep the whole
// dialog inside the current monitor. Exceptional long errors remain selectable
// and keyboard-scrollable, without a permanently visible scrollbar.
static void fitErrorDialog(HWND h){
    HWND e=GetDlgItem(h,IDC_ERROR_TEXT),ok=GetDlgItem(h,IDOK);
    RECT win{},client{},er{},br{};GetWindowRect(h,&win);GetClientRect(h,&client);
    GetWindowRect(e,&er);GetWindowRect(ok,&br);
    MapWindowPoints(nullptr,h,reinterpret_cast<POINT*>(&er),2);
    MapWindowPoints(nullptr,h,reinterpret_cast<POINT*>(&br),2);
    RECT units{0,0,0,6};MapDialogRect(h,&units);const int gap=(std::max)(4L,units.bottom);
    HDC dc=GetDC(e);if(!dc)return;
    HFONT font=reinterpret_cast<HFONT>(SendMessageW(e,WM_GETFONT,0,0));
    HGDIOBJ old=font?SelectObject(dc,font):nullptr;TEXTMETRICW tm{};BOOL measured=GetTextMetricsW(dc,&tm);
    if(old)SelectObject(dc,old);ReleaseDC(e,dc);if(!measured)return;
    const int lines=(std::max)(1,static_cast<int>(SendMessageW(e,EM_GETLINECOUNT,0,0)));
    RECT fmt{},ec{};SendMessageW(e,EM_GETRECT,0,reinterpret_cast<LPARAM>(&fmt));GetClientRect(e,&ec);
    const int inset=(std::max)(0L,fmt.top)+(std::max)(0L,ec.bottom-fmt.bottom);
    const int minHeight=gap*3;
    const int nonClient=(win.bottom-win.top)-client.bottom;
    MONITORINFO mi{sizeof(mi)};if(!GetMonitorInfoW(MonitorFromWindow(h,MONITOR_DEFAULTTONEAREST),&mi))return;
    const int workHeight=mi.rcWork.bottom-mi.rcWork.top;
    const int buttonHeight=br.bottom-br.top;
    const int maxHeight=(std::max)(minHeight,workHeight-nonClient-static_cast<int>(er.top)-buttonHeight-gap*4);
    const long long desired=static_cast<long long>(lines)*tm.tmHeight+inset+gap/2;
    const int textHeight=static_cast<int>((std::min)(static_cast<long long>(maxHeight),(std::max)(static_cast<long long>(minHeight),desired)));
    const int buttonY=er.top+textHeight+gap;
    const int height=buttonY+buttonHeight+gap+nonClient;
    const int width=win.right-win.left;
    const int x=(std::max)(mi.rcWork.left,(std::min)(win.left,mi.rcWork.right-width));
    const int y=(std::max)(mi.rcWork.top,(std::min)(win.top+(win.bottom-win.top-height)/2,mi.rcWork.bottom-height));
    SetWindowPos(e,nullptr,er.left,er.top,er.right-er.left,textHeight,SWP_NOZORDER|SWP_NOACTIVATE);
    SetWindowPos(ok,nullptr,br.left,buttonY,br.right-br.left,buttonHeight,SWP_NOZORDER|SWP_NOACTIVATE);
    SetWindowPos(h,nullptr,x,y,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
}
static INT_PTR CALLBACK errorProc(HWND h,UINT msg,WPARAM w,LPARAM l){
    auto* d=reinterpret_cast<ErrorData*>(GetWindowLongPtrW(h,DWLP_USER));
    if(msg==WM_INITDIALOG){
        d=reinterpret_cast<ErrorData*>(l);SetWindowLongPtrW(h,DWLP_USER,l);setWindowIcons(h);
        S text;for(size_t i=0;i<d->text.size();++i){if(d->text[i]==L'\n'&&(i==0||d->text[i-1]!=L'\r'))text+=L'\r';text+=d->text[i];}
        SendDlgItemMessageW(h,IDC_ERROR_TEXT,EM_SETLIMITTEXT,0,0);SetDlgItemTextW(h,IDC_ERROR_TEXT,text.c_str());
        SendDlgItemMessageW(h,IDC_ERROR_TEXT,EM_SETSEL,0,0);
        HICON icon=LoadIconW(nullptr,d->flags==MB_ICONWARNING?IDI_WARNING:IDI_ERROR);
        SendDlgItemMessageW(h,IDC_ERROR_ICON,STM_SETICON,reinterpret_cast<WPARAM>(icon),0);
        d->theme.init(h);fitErrorDialog(h);SetForegroundWindow(h);SetFocus(GetDlgItem(h,IDOK));return FALSE;
    }
    INT_PTR result=0;if(d&&d->theme.handle(h,msg,w,l,result))return result;
    if(msg==WM_COMMAND&&(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL)){EndDialog(h,IDOK);return TRUE;}
    if(msg==WM_CLOSE){EndDialog(h,IDOK);return TRUE;}return FALSE;
}
static void showError(HWND owner,const S& s,UINT flags){
    ErrorData d{s,flags,{}};
    if(DialogBoxParamW(instance,MAKEINTRESOURCEW(IDD_ERROR),owner,errorProc,reinterpret_cast<LPARAM>(&d))==-1)
        MessageBoxW(owner,s.c_str(),Title,MB_OK|flags|MB_SETFOREGROUND);
}
static INT_PTR CALLBACK dialogProc(HWND h,UINT msg,WPARAM w,LPARAM l){auto* d=reinterpret_cast<DialogData*>(GetWindowLongPtrW(h,DWLP_USER));if(msg==WM_INITDIALOG){setWindowIcons(h);d=reinterpret_cast<DialogData*>(l);SetWindowLongPtrW(h,DWLP_USER,l);bool dirs=std::any_of(d->items->begin(),d->items->end(),[](const Item& i){return i.dir;});if(dirs&&(d->opt.mode==Each||d->opt.mode==Ext))d->opt.mode=Custom;SetDlgItemTextW(h,IDC_SUMMARY,(std::to_wstring(d->items->size())+L" selected items").c_str());SetDlgItemTextW(h,IDC_NAME,d->opt.name.c_str());SetDlgItemTextW(h,IDC_FORMAT,d->opt.format.c_str());SendDlgItemMessageW(h,IDC_NAME,EM_SETLIMITTEXT,255,0);SendDlgItemMessageW(h,IDC_FORMAT,EM_SETLIMITTEXT,255,0);SetDlgItemTextW(h,IDC_HINT,L"Existing files never overwritten.");EnableWindow(GetDlgItem(h,IDC_EACH),!dirs);EnableWindow(GetDlgItem(h,IDC_EXT),!dirs);selectMode(h,d->opt.mode);d->initializing=false;d->theme.init(h);
        if(iniFlag(L"ShowAtCursor")){POINT p;GetCursorPos(&p);RECT r;GetWindowRect(h,&r);MONITORINFO mi{sizeof(mi)};if(GetMonitorInfoW(MonitorFromPoint(p,MONITOR_DEFAULTTONEAREST),&mi)){int width=r.right-r.left,height=r.bottom-r.top;int x=(std::max)(mi.rcWork.left,(std::min)(p.x,mi.rcWork.right-width));int y=(std::max)(mi.rcWork.top,(std::min)(p.y,mi.rcWork.bottom-height));SetWindowPos(h,nullptr,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER);}}
        int focus=d->opt.mode==Custom?IDC_NAME:d->opt.mode==Date?IDC_FORMAT:d->opt.mode==Each?IDC_EACH:IDC_EXT;SetFocus(GetDlgItem(h,focus));if(focus==IDC_NAME||focus==IDC_FORMAT)SendDlgItemMessageW(h,focus,EM_SETSEL,0,-1);SetForegroundWindow(h);return FALSE;
    }if(!d)return FALSE;INT_PTR result=0;if(d->theme.handle(h,msg,w,l,result))return result;if(msg==WM_COMMAND){int id=LOWORD(w),code=HIWORD(w);if(!d->initializing&&code==EN_CHANGE){if(id==IDC_NAME)selectMode(h,Custom);if(id==IDC_FORMAT)selectMode(h,Date);}if(id==IDOK){try{d->opt.mode=selectedMode(h);d->opt.name=controlText(h,IDC_NAME);d->opt.format=controlText(h,IDC_FORMAT);d->jobs=plan(*d->items,d->opt,false);EndDialog(h,IDOK);}catch(const Failure& e){showError(h,e.text,MB_ICONWARNING);}catch(...){showError(h,L"Unexpected error.",MB_ICONERROR);}return TRUE;}if(id==IDCANCEL){EndDialog(h,IDCANCEL);return TRUE;}}return FALSE;}
static bool choose(const std::vector<Item>& items,std::vector<Job>& jobs){DialogData d;d.items=&items;S m=getSetting(L"Mode",L"0");if(m.size()==1&&m[0]>=L'0'&&m[0]<=L'3')d.opt.mode=Mode(m[0]-L'0');d.opt.name=getSetting(L"Name",L"");d.opt.format=getSetting(L"DateFormat",L"yyyy-MM-dd_HH-mm-ss");INT_PTR r=DialogBoxParamW(instance,MAKEINTRESOURCEW(IDD_OPTIONS),nullptr,dialogProc,reinterpret_cast<LPARAM>(&d));if(r==-1)fail(L"Cannot open options dialog: "+errorText(GetLastError()));if(r!=IDOK)return false;jobs=std::move(d.jobs);try{setReg(SettingsKey,L"Mode",std::to_wstring(d.opt.mode));setReg(SettingsKey,L"Name",d.opt.name);setReg(SettingsKey,L"DateFormat",d.opt.format);}catch(const Failure&){}return true;}
static int run(const Paths& paths,const Options* explicitOptions=nullptr){try{auto items=inspect(paths);if(explicitOptions)execute(plan(items,*explicitOptions,false));else if(items.size()==1)execute(plan(items,Options{},true));else{std::vector<Job> jobs;if(choose(items,jobs))execute(jobs);}return 0;}catch(const Failure& e){inform(e.text);return 1;}catch(...){inform(L"Unexpected error; check which items have already moved.");return 1;}}

// Local COM server; Explorer never loads a Files2FolderNext DLL.
struct Pending{Paths paths;S error;};
static std::deque<Pending> pending;
static LONG objectCount=0,lockCount=0;
static DWORD serverThread=0;
static ULONGLONG lastActivity=0;
static void touch(){lastActivity=GetTickCount64();}
static void enqueue(Pending p){pending.push_back(std::move(p));touch();PostThreadMessageW(serverThread,WM_APP+1,0,0);}
static Paths fromData(IDataObject* obj){
    if(!obj)fail(L"No selection received.");Paths p;FORMATETC fmt={CF_HDROP,nullptr,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};STGMEDIUM st{};
    if(SUCCEEDED(obj->GetData(&fmt,&st))){struct Guard{STGMEDIUM* s;~Guard(){ReleaseStgMedium(s);}}guard{&st};HDROP drop=reinterpret_cast<HDROP>(st.hGlobal);UINT count=DragQueryFileW(drop,0xffffffff,nullptr,0);if(count){p.reserve(count);for(UINT i=0;i<count;++i){UINT n=DragQueryFileW(drop,i,nullptr,0);if(!n)fail(L"Cannot read selected path.");std::vector<wchar_t>b(size_t(n)+1);if(DragQueryFileW(drop,i,b.data(),n+1)!=n)fail(L"Cannot read selected path.");p.emplace_back(b.data(),n);}return p;}}
    IShellItemArray* arr=nullptr;HRESULT hr=SHCreateShellItemArrayFromDataObject(obj,IID_IShellItemArray,reinterpret_cast<void**>(&arr));if(FAILED(hr)||!arr)fail(L"Selection does not contain filesystem paths.");struct ArrGuard{IShellItemArray* a;~ArrGuard(){a->Release();}} ag{arr};DWORD n=0;if(FAILED(arr->GetCount(&n)))fail(L"Cannot read selected items.");p.reserve(n);for(DWORD i=0;i<n;++i){IShellItem* it=nullptr;if(FAILED(arr->GetItemAt(i,&it)))fail(L"Cannot read selected item.");PWSTR raw=nullptr;hr=it->GetDisplayName(SIGDN_FILESYSPATH,&raw);it->Release();if(FAILED(hr)||!raw){if(raw)CoTaskMemFree(raw);fail(L"Virtual items are not supported.");}try{p.emplace_back(raw);}catch(...){CoTaskMemFree(raw);throw;}CoTaskMemFree(raw);}if(p.empty())fail(L"No selected filesystem items.");return p;
}
class DropHandler final:public IDropTarget{LONG refs=1;public:DropHandler(){++objectCount;touch();}~DropHandler(){--objectCount;touch();}HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{if(!out)return E_POINTER;*out=nullptr;if(IsEqualIID(iid,IID_IUnknown)||IsEqualIID(iid,IID_IDropTarget)){*out=static_cast<IDropTarget*>(this);AddRef();return S_OK;}return E_NOINTERFACE;}ULONG STDMETHODCALLTYPE AddRef()override{return InterlockedIncrement(&refs);}ULONG STDMETHODCALLTYPE Release()override{ULONG n=InterlockedDecrement(&refs);if(!n)delete this;return n;}HRESULT STDMETHODCALLTYPE DragEnter(IDataObject*,DWORD,POINTL,DWORD* e)override{if(e)*e&=DROPEFFECT_COPY;return S_OK;}HRESULT STDMETHODCALLTYPE DragOver(DWORD,POINTL,DWORD* e)override{if(e)*e&=DROPEFFECT_COPY;return S_OK;}HRESULT STDMETHODCALLTYPE DragLeave()override{return S_OK;}HRESULT STDMETHODCALLTYPE Drop(IDataObject* obj,DWORD,POINTL,DWORD* e)override{if(e)*e=DROPEFFECT_NONE;try{try{enqueue({fromData(obj),L""});}catch(const Failure& f){enqueue({{},f.text});}return S_OK;}catch(...){return E_OUTOFMEMORY;}}};
class Factory final:public IClassFactory{LONG refs=1;public:HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** out)override{if(!out)return E_POINTER;*out=nullptr;if(IsEqualIID(iid,IID_IUnknown)||IsEqualIID(iid,IID_IClassFactory)){*out=static_cast<IClassFactory*>(this);AddRef();return S_OK;}return E_NOINTERFACE;}ULONG STDMETHODCALLTYPE AddRef()override{return InterlockedIncrement(&refs);}ULONG STDMETHODCALLTYPE Release()override{ULONG n=InterlockedDecrement(&refs);if(!n)delete this;return n;}HRESULT STDMETHODCALLTYPE CreateInstance(IUnknown* outer,REFIID iid,void** out)override{if(!out)return E_POINTER;*out=nullptr;if(outer)return CLASS_E_NOAGGREGATION;auto* d=new(std::nothrow) DropHandler;if(!d)return E_OUTOFMEMORY;HRESULT hr=d->QueryInterface(iid,out);d->Release();return hr;}HRESULT STDMETHODCALLTYPE LockServer(BOOL lock)override{if(lock)++lockCount;else if(lockCount>0)--lockCount;touch();return S_OK;}};
static int server(){serverThread=GetCurrentThreadId();MSG msg{};PeekMessageW(&msg,nullptr,0,0,PM_NOREMOVE);auto* f=new(std::nothrow) Factory;if(!f)return 1;DWORD cookie=0;HRESULT hr=CoRegisterClassObject(DropClsid,f,CLSCTX_LOCAL_SERVER,REGCLS_MULTIPLEUSE,&cookie);f->Release();if(FAILED(hr))return 1;touch();bool started=false,stop=false;while(!stop){while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){if(msg.message==WM_QUIT){stop=true;break;}TranslateMessage(&msg);DispatchMessageW(&msg);}if(stop)break;if(!pending.empty()){Pending p=std::move(pending.front());pending.pop_front();started=true;if(p.error.empty())run(p.paths);else inform(p.error);touch();continue;}ULONGLONG elapsed=GetTickCount64()-lastActivity;DWORD timeout=started?1500:30000;if(objectCount==0&&lockCount==0&&elapsed>=timeout)break;MsgWaitForMultipleObjects(0,nullptr,FALSE,objectCount||lockCount?1000:DWORD(timeout-(std::min)(elapsed,ULONGLONG(timeout))),QS_ALLINPUT);}CoRevokeClassObject(cookie);return 0;}

// COM appends -Embedding to LocalServer32. Accept legacy duplicate switches too.
static bool embeddingArg(const S& s){return same(s,L"--embedding")||same(s,L"-Embedding")||same(s,L"/Embedding");}
int WINAPI wWinMain(HINSTANCE h,HINSTANCE,PWSTR,int){instance=h;INITCOMMONCONTROLSEX ic{sizeof(ic),ICC_STANDARD_CLASSES};InitCommonControlsEx(&ic);HRESULT hr=OleInitialize(nullptr);if(FAILED(hr))return 1;int result=1;int argc=0;LPWSTR* argv=CommandLineToArgvW(GetCommandLineW(),&argc);try{if(!argv)fail(L"Cannot read command line.");Paths args;for(int i=1;i<argc;++i)args.emplace_back(argv[i]);if(args.empty()){bool installed=registered();MSGBOXPARAMSW mb{};mb.cbSize=sizeof(mb);mb.hInstance=instance;mb.lpszText=installed?L"Remove Files 2 Folder Next from the context menu?":L"Register Files 2 Folder Next in your context menu?";mb.lpszCaption=L"Files 2 Folder Next v0.1.4";mb.dwStyle=MB_YESNO|MB_USERICON;mb.lpszIcon=MAKEINTRESOURCEW(IDI_APP);int a=MessageBoxIndirectW(&mb);if(a==IDYES){registration(!installed);inform(installed?L"Context menu removed.":L"Context menu registered.",MB_ICONINFORMATION);}result=0;}
        else if(!args.empty()&&std::all_of(args.begin(),args.end(),embeddingArg))result=server();
        else if(args.size()==1&&(args[0]==L"-s"||args[0]==L"-su"||args[0]==L"--install"||args[0]==L"--uninstall")){quiet=args[0]==L"-s"||args[0]==L"-su";registration(args[0]==L"-s"||args[0]==L"--install");result=0;}
        else{Options o;const Options* op=nullptr;size_t i=0;if(args[i]==L"--quiet"){quiet=true;++i;}if(i<args.size()&&args[i]==L"--mode"){if(++i>=args.size())fail(L"Missing mode.");S m=args[i++];if(m==L"each")o.mode=Each;else if(m==L"ext")o.mode=Ext;else if(m==L"custom"||m==L"date"){o.mode=m==L"custom"?Custom:Date;if(i>=args.size())fail(L"Missing folder name or date format.");if(o.mode==Custom)o.name=args[i++];else o.format=args[i++];}else fail(L"Unknown mode.");op=&o;}if(i<args.size()&&args[i]==L"--")++i;result=run(Paths(args.begin()+i,args.end()),op);}}
    catch(const Failure& e){inform(e.text);result=1;}catch(...){inform(L"Unexpected error.");result=1;}if(argv)LocalFree(argv);OleUninitialize();return result;}
