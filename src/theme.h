#pragma once
#include <dwmapi.h>
#include <uxtheme.h>

// Dialog-local appearance; no hooks in Explorer, no private uxtheme ordinals.
class DialogTheme {
    bool dark_ = false;
    HBRUSH bg_ = CreateSolidBrush(RGB(32,32,32));
    HBRUSH edit_ = CreateSolidBrush(RGB(43,43,43));
    static constexpr COLORREF background = RGB(32,32,32);
    static constexpr COLORREF foreground = RGB(240,240,240);
    static constexpr COLORREF disabled = RGB(150,150,150);
    static constexpr COLORREF border = RGB(115,115,115);
    static constexpr COLORREF accent = RGB(104,189,239);
    static bool preferDark() {
        HIGHCONTRASTW hc{}; hc.cbSize=sizeof(hc);
        if(!SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof(hc),&hc,0) || (hc.dwFlags&HCF_HIGHCONTRASTON)) return false;
        DWORD v=1,n=sizeof(v);
        return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,nullptr,&v,&n)==ERROR_SUCCESS && v==0;
    }
    static int scale(HWND h,int x) {
        RECT r{0,0,x,0}; MapDialogRect(GetParent(h),&r); return (std::max)(1L,r.right);
    }
    static void fill(HDC dc,const RECT& r,COLORREF c) {
        SetDCBrushColor(dc,c); FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    static void outline(HDC dc,RECT r,COLORREF c) {
        SetDCBrushColor(dc,c); FrameRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));
    }
    static void paintButton(HWND h,HDC dc) {
        RECT r{};GetClientRect(h,&r);int saved=SaveDC(dc);if(!saved)return;
        fill(dc,r,background);
        const auto style=GetWindowLongPtrW(h,GWL_STYLE);
        const auto type=style&BS_TYPEMASK;
        const bool radio=type==BS_AUTORADIOBUTTON||type==BS_RADIOBUTTON;
        const bool enabled=IsWindowEnabled(h)!=FALSE;
        const auto state=SendMessageW(h,BM_GETSTATE,0,0);
        const bool pressed=(state&BST_PUSHED)!=0;
        const bool focused=GetFocus()==h;
        POINT screen{};GetCursorPos(&screen);POINT p=screen;ScreenToClient(h,&p);
        const bool hover=enabled&&PtInRect(&r,p)&&WindowFromPoint(screen)==h;
        const auto ui=SendMessageW(h,WM_QUERYUISTATE,0,0);
        HFONT font=reinterpret_cast<HFONT>(SendMessageW(h,WM_GETFONT,0,0));
        if(font)SelectObject(dc,font);
        SetBkMode(dc,TRANSPARENT);SetTextColor(dc,enabled?foreground:disabled);
        wchar_t text[512]{};GetWindowTextW(h,text,512);
        RECT tr=r;UINT tf=DT_SINGLELINE|DT_VCENTER;
        if(ui&UISF_HIDEACCEL)tf|=DT_HIDEPREFIX;
        if(radio){
            int d=(std::min)(scale(h,8),static_cast<int>((std::max)(1L,r.bottom-2)));int y=(r.bottom-d)/2;
            bool checked=SendMessageW(h,BM_GETCHECK,0,0)==BST_CHECKED;
            COLORREF edge=!enabled?disabled:checked?accent:hover?foreground:border;
            SelectObject(dc,GetStockObject(DC_PEN));SelectObject(dc,GetStockObject(DC_BRUSH));
            SetDCPenColor(dc,edge);SetDCBrushColor(dc,pressed?RGB(63,63,63):background);
            Ellipse(dc,1,y,1+d,y+d);
            if(checked){int a=(std::max)(2,d/4);SetDCPenColor(dc,edge);SetDCBrushColor(dc,edge);Ellipse(dc,1+a,y+a,1+d-a,y+d-a);}
            tr.left=1+d+scale(h,3);tf|=DT_LEFT;
        }else{
            fill(dc,r,!enabled?RGB(40,40,40):pressed?RGB(69,69,69):hover?RGB(59,59,59):RGB(45,45,45));
            outline(dc,r,enabled&&(type==BS_DEFPUSHBUTTON||focused)?accent:border);
            InflateRect(&tr,-scale(h,3),0);tf|=DT_CENTER;
        }
        DrawTextW(dc,text,-1,&tr,tf);
        if(focused&&!(ui&UISF_HIDEFOCUS)){
            RECT f=radio?tr:r;InflateRect(&f,-1,-2);if(f.right>f.left&&f.bottom>f.top)DrawFocusRect(dc,&f);
        }
        RestoreDC(dc,saved);
    }
    static LRESULT CALLBACK childProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data) {
        auto* t=reinterpret_cast<DialogTheme*>(data);
        if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,childProc,id);return DefSubclassProc(h,msg,w,l);}
        if(t->dark_){
            if(msg==WM_PAINT){PAINTSTRUCT ps{};HDC dc=BeginPaint(h,&ps);if(dc)paintButton(h,dc);EndPaint(h,&ps);return 0;}
            if(msg==WM_PRINTCLIENT){paintButton(h,reinterpret_cast<HDC>(w));return 0;}
            if(msg==WM_ERASEBKGND)return 1;
            if(msg==WM_MOUSEMOVE){TRACKMOUSEEVENT tm{sizeof(tm),TME_LEAVE,h,0};TrackMouseEvent(&tm);}
        }
        const bool wasDark=t->dark_;
        LRESULT result=DefSubclassProc(h,msg,w,l);
        if(wasDark && IsWindow(h))switch(msg){
            case BM_SETCHECK:case BM_SETSTATE:case BM_SETSTYLE:case WM_ENABLE:case WM_SETFOCUS:case WM_KILLFOCUS:
            case WM_MOUSEMOVE:case WM_MOUSELEAVE:case WM_LBUTTONDOWN:case WM_LBUTTONUP:case WM_KEYDOWN:case WM_KEYUP:
            case WM_CAPTURECHANGED:case WM_UPDATEUISTATE:case WM_SETTEXT: InvalidateRect(h,nullptr,FALSE);break;
        }
        return result;
    }
    // Paint only the non-client frame; the native edit still handles text, IME,
    // selection, accessibility, and keyboard navigation.
    static void paintEditFrame(HWND h) {
        RECT outer{},client{};
        if(!GetWindowRect(h,&outer)||!GetClientRect(h,&client))return;
        MapWindowPoints(h,nullptr,reinterpret_cast<POINT*>(&client),2);
        OffsetRect(&client,-outer.left,-outer.top);
        OffsetRect(&outer,-outer.left,-outer.top);
        HDC dc=GetWindowDC(h);if(!dc)return;
        int saved=SaveDC(dc);
        if(saved){
            ExcludeClipRect(dc,client.left,client.top,client.right,client.bottom);
            const COLORREF edge=!IsWindowEnabled(h)?RGB(58,58,58):GetFocus()==h?RGB(83,120,139):RGB(77,77,77);
            fill(dc,outer,edge);
            RestoreDC(dc,saved);
        }
        ReleaseDC(h,dc);
    }
    static LRESULT CALLBACK editProc(HWND h,UINT msg,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
        auto* t=reinterpret_cast<DialogTheme*>(data);
        if(msg==WM_NCDESTROY){RemoveWindowSubclass(h,editProc,id);return DefSubclassProc(h,msg,w,l);}
        const bool dark=t->dark_;
        if(dark&&msg==WM_NCPAINT){paintEditFrame(h);return 0;}
        LRESULT result=DefSubclassProc(h,msg,w,l);
        if(dark&&IsWindow(h)&&(msg==WM_SETFOCUS||msg==WM_KILLFOCUS||msg==WM_ENABLE||msg==WM_NCACTIVATE))
            RedrawWindow(h,nullptr,nullptr,RDW_FRAME|RDW_INVALIDATE|RDW_NOCHILDREN);
        return result;
    }
    static BOOL CALLBACK installChild(HWND h,LPARAM p){
        wchar_t cls[32]{};GetClassNameW(h,cls,32);
        if(lstrcmpiW(cls,L"Button")==0)SetWindowSubclass(h,childProc,1,static_cast<DWORD_PTR>(p));
        else if(lstrcmpiW(cls,L"Edit")==0&&GetDlgCtrlID(h)!=IDC_ERROR_TEXT)
            SetWindowSubclass(h,editProc,2,static_cast<DWORD_PTR>(p));
        return TRUE;
    }
    static BOOL CALLBACK updateChild(HWND h,LPARAM p){
        wchar_t cls[32]{};GetClassNameW(h,cls,32);
        // Disable themed edit frames in dark mode; paint them ourselves instead.
        // Restore the OS theme for light and high-contrast modes.
        if(lstrcmpiW(cls,L"Edit")==0)SetWindowTheme(h,p?L"":nullptr,p?L"":nullptr);
        return TRUE;
    }
    void refresh(HWND h,bool initial){
        bool now=bg_&&edit_&&preferDark();
        if(!initial&&now==dark_)return;
        dark_=now;BOOL value=dark_?TRUE:FALSE;
        // 20 is the documented Windows 11 attribute; 19 is a best-effort older Windows 10 fallback.
        if(FAILED(DwmSetWindowAttribute(h,20,&value,sizeof(value))))DwmSetWindowAttribute(h,19,&value,sizeof(value));
        EnumChildWindows(h,updateChild,dark_?1:0);
        RedrawWindow(h,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_FRAME);
    }
public:
    DialogTheme()=default;
    DialogTheme(const DialogTheme&)=delete;
    DialogTheme& operator=(const DialogTheme&)=delete;
    ~DialogTheme(){if(bg_)DeleteObject(bg_);if(edit_)DeleteObject(edit_);}
    void init(HWND h){EnumChildWindows(h,installChild,reinterpret_cast<LPARAM>(this));refresh(h,true);}
    bool handle(HWND h,UINT msg,WPARAM w,LPARAM l,INT_PTR& result){
        if(msg==WM_SETTINGCHANGE||msg==WM_THEMECHANGED||msg==WM_SYSCOLORCHANGE){refresh(h,false);return false;}
        // Read-only error text blends with the dialog, including light/high contrast.
        if((msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT)&&GetDlgCtrlID(reinterpret_cast<HWND>(l))==IDC_ERROR_TEXT){
            HDC dc=reinterpret_cast<HDC>(w);
            SetTextColor(dc,dark_?foreground:GetSysColor(COLOR_BTNTEXT));
            SetBkColor(dc,dark_?background:GetSysColor(COLOR_3DFACE));SetBkMode(dc,OPAQUE);
            result=reinterpret_cast<INT_PTR>(dark_?bg_:GetSysColorBrush(COLOR_3DFACE));return true;
        }
        if(!dark_)return false;
        if(msg==WM_ERASEBKGND){RECT r{};GetClientRect(h,&r);FillRect(reinterpret_cast<HDC>(w),&r,bg_);result=TRUE;return true;}
        if(msg==WM_CTLCOLORDLG){result=reinterpret_cast<INT_PTR>(bg_);return true;}
        if(msg==WM_CTLCOLORSTATIC||msg==WM_CTLCOLOREDIT||msg==WM_CTLCOLORBTN){
            HDC dc=reinterpret_cast<HDC>(w);HWND child=reinterpret_cast<HWND>(l);
            wchar_t cls[32]{};GetClassNameW(child,cls,32);bool edit=lstrcmpiW(cls,L"Edit")==0;
            SetTextColor(dc,IsWindowEnabled(child)?foreground:disabled);
            SetBkColor(dc,edit?RGB(43,43,43):background);SetBkMode(dc,edit?OPAQUE:TRANSPARENT);
            result=reinterpret_cast<INT_PTR>(edit?edit_:bg_);return true;
        }
        return false;
    }
};
