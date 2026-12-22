// The installer's one window: a folder, four discs, a button and a bar.
//
//   "GHClassicX Installer.exe"                                    the window
//   ... --prepare <folder> <gh2> <gh2 360> <gh1> <80s> [log]      the same work without it ("" for none)
//   ... --picture <out.bmp> [folder gh2 360 gh1 80s]              a picture of the window, never shown
#include "prepare.h"

#include <windows.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <shellapi.h>
#include <shobjidl.h>
#include <uxtheme.h>

#include <cstdio>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

namespace
{
    using namespace prepare;
    enum { kFolder = 0, kRows = 1 + kDiscs, kPath = 100, kBrowse = 200, kGo = 300, kTimer = 1 };
    enum { kFinished = WM_APP };

    constexpr COLORREF kBack = RGB(30, 30, 32), kField = RGB(45, 45, 48), kEdge = RGB(82, 82, 88), kInk = RGB(236, 236, 238),
                       kDim = RGB(128, 128, 134), kAccent = RGB(214, 92, 40), kPressed = RGB(62, 62, 67);
    HBRUSH s_back, s_field;

    HWND s_window, s_path[kRows], s_browse[kRows], s_go, s_bar, s_status;
    Job *s_job;
    bool s_working, s_close;
    std::wstring s_result;
    UINT s_dpi = 96;

    int px(int v) { return MulDiv(v, static_cast<int>(s_dpi), 96); }
    std::wstring textOf(HWND h)
    {
        std::wstring s(static_cast<size_t>(GetWindowTextLengthW(h)), L'\0');
        GetWindowTextW(h, s.data(), static_cast<int>(s.size()) + 1);
        return s;
    }
    std::filesystem::path beside() // the Xbox program, next to the installer
    {
        wchar_t name[32768];
        GetModuleFileNameW(nullptr, name, 32768);
        return std::filesystem::path(name).parent_path() / L"Xbox" / L"default.xbe";
    }
    void show(int row, const std::wstring &path) // its end: the name is what tells discs apart
    {
        SetWindowTextW(s_path[row], path.c_str());
        SendMessageW(s_path[row], EM_SETSEL, path.size(), static_cast<LPARAM>(path.size()));
    }
    void enable()
    {
        for (int i = 0; i < kRows; ++i)
        {
            SendMessageW(s_path[i], EM_SETREADONLY, s_working, 0); // disabled, its text could not be light
            EnableWindow(s_browse[i], !s_working);
        }
        SetWindowTextW(s_go, s_working ? L"Stop" : L"Install");
        EnableWindow(s_go, s_working || (!textOf(s_path[kFolder]).empty() && !textOf(s_path[1 + kGh2]).empty()));
    }

    std::wstring pick(bool folder, const wchar_t *title)
    {
        std::wstring out;
        IFileOpenDialog *dialog = nullptr;
        if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dialog))))
            return out;
        DWORD options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : FOS_FILEMUSTEXIST));
        dialog->SetTitle(title);
        const COMDLG_FILTERSPEC kinds[] = {{L"Disc images (*.iso)", L"*.iso"}, {L"All files", L"*.*"}};
        if (!folder)
            dialog->SetFileTypes(2, kinds);
        IShellItem *item = nullptr;
        if (SUCCEEDED(dialog->Show(s_window)) && SUCCEEDED(dialog->GetResult(&item)))
        {
            wchar_t *path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
            {
                out = path;
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
        return out;
    }

    // A disc goes to its own row whichever it was picked for.
    void take(const std::wstring &image, int row)
    {
        std::wstring why;
        const Disc is = identify(image, why);
        if (is == kDiscs)
        {
            MessageBoxW(s_window, (image + L"\n\n" + why).c_str(), L"Guitar Hero Classic X", MB_ICONWARNING);
            return;
        }
        if (row != 1 + is && row > 0)
            SetWindowTextW(s_status, (std::wstring(L"That was ") + kNames[is] + L", so it went to its own line.").c_str());
        show(1 + is, image);
        enable();
    }

    void start()
    {
        delete s_job;
        s_job = new Job;
        s_job->to = textOf(s_path[kFolder]);
        for (int d = 0; d < kDiscs; ++d)
            s_job->disc[d] = textOf(s_path[1 + d]);
        s_job->program = beside();
        s_working = true;
        enable();
        SetTimer(s_window, kTimer, 100, nullptr);
        std::thread([] { s_result = run(*s_job); PostMessageW(s_window, kFinished, 0, 0); }).detach();
    }

    void finished()
    {
        KillTimer(s_window, kTimer);
        s_working = false;
        const bool ready = s_result.empty();
        SendMessageW(s_bar, PBM_SETPOS, ready ? 1000 : 0, 0);
        SetWindowTextW(s_status, ready ? L"Ready. Copy the folder to your Xbox." : L"Not finished.");
        enable();
        if (s_close)
        {
            DestroyWindow(s_window);
            return;
        }
        // The disc layer keeps what it opened, so one window prepares once.
        EnableWindow(s_go, FALSE);
        if (ready)
            MessageBoxW(s_window, (L"Everything is ready in\n" + s_job->to.wstring() + L"\n\nCopy that folder to your Xbox's games folder.").c_str(),
                        L"Guitar Hero Classic X", MB_ICONINFORMATION);
        else
        {
            MessageBoxW(s_window, s_result.c_str(), L"Guitar Hero Classic X", MB_ICONWARNING);
            wchar_t self[32768];
            GetModuleFileNameW(nullptr, self, 32768);
            std::wstring line = L"\"" + std::wstring(self) + L"\" --again";
            for (HWND h : s_path)
                line += L" \"" + textOf(h) + L"\"";
            STARTUPINFOW si{};
            si.cb = sizeof si;
            PROCESS_INFORMATION pi{};
            if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi))
            {
                CloseHandle(pi.hThread);
                CloseHandle(pi.hProcess);
            }
            DestroyWindow(s_window);
        }
    }

    HWND make(const wchar_t *kind, const wchar_t *text, DWORD style, DWORD edge, int x, int y, int w, int h, int id, HFONT font)
    {
        HWND c = CreateWindowExW(edge, kind, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), s_window,
                                 reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), GetModuleHandleW(nullptr), nullptr);
        SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        return c;
    }

    void frames(HDC dc) // the edge round each path
    {
        const HBRUSH edge = CreateSolidBrush(kEdge);
        for (int i = 0; i < kRows; ++i)
        {
            const int y = 80 + i * 44;
            RECT box{px(194), px(y), px(524), px(y + 24)};
            FillRect(dc, &box, s_field);
            FrameRect(dc, &box, edge);
        }
        DeleteObject(edge);
    }

    void button(const DRAWITEMSTRUCT &d)
    {
        const bool off = d.itemState & ODS_DISABLED, down = d.itemState & ODS_SELECTED, main = d.CtlID == kGo && !off && !s_working;
        const HBRUSH fill = CreateSolidBrush(main ? (down ? RGB(176, 72, 28) : kAccent) : down ? kPressed : kField);
        const HBRUSH edge = CreateSolidBrush(d.itemState & ODS_FOCUS ? kInk : main ? kAccent : kEdge);
        RECT box = d.rcItem;
        FillRect(d.hDC, &box, fill);
        FrameRect(d.hDC, &box, edge);
        DeleteObject(fill);
        DeleteObject(edge);
        SetBkMode(d.hDC, TRANSPARENT);
        SetTextColor(d.hDC, off ? kDim : kInk);
        DrawTextW(d.hDC, textOf(d.hwndItem).c_str(), -1, &box, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    constexpr int kWide = 640, kTall = 424;
    void build()
    {
        NONCLIENTMETRICSW m{};
        m.cbSize = sizeof m;
        SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof m, &m, 0, s_dpi);
        const HFONT font = CreateFontIndirectW(&m.lfMessageFont);
        LOGFONTW big = m.lfMessageFont;
        big.lfHeight = big.lfHeight * 8 / 5;
        const HFONT title = CreateFontIndirectW(&big);
        make(L"STATIC", L"Guitar Hero Classic X", 0, 0, 20, 14, 600, 28, 0, title);
        make(L"STATIC", L"Prepares the game for your Xbox from your own discs. The disc images are not changed.", 0, 0, 20, 46, 600, 18, 0, font);
        for (int i = 0; i < kRows; ++i)
        {
            const int y = 80 + i * 44;
            const std::wstring label = i == kFolder ? L"Guitar Hero Classic X folder" : kNames[i - 1];
            make(L"STATIC", label.c_str(), 0, 0, 20, y + 4, 170, 18, 0, font);
            s_path[i] = make(L"EDIT", L"", WS_TABSTOP | ES_AUTOHSCROLL, 0, 200, y + 4, 318, 17, kPath + i, font); // in frames()
            s_browse[i] = make(L"BUTTON", L"Browse...", WS_TABSTOP | BS_OWNERDRAW, 0, 532, y - 1, 88, 26, kBrowse + i, font);
        }
        s_bar = make(PROGRESS_CLASSW, L"", 0, 0, 20, 312, 600, 18, 0, font);
        SetWindowTheme(s_bar, L"", L""); // the themed one has no colours of ours
        SetWindowLongPtrW(s_bar, GWL_EXSTYLE, GetWindowLongPtrW(s_bar, GWL_EXSTYLE) & ~WS_EX_STATICEDGE);
        SetWindowPos(s_bar, nullptr, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
        SendMessageW(s_bar, PBM_SETBARCOLOR, 0, kAccent);
        SendMessageW(s_bar, PBM_SETBKCOLOR, 0, kField);
        SendMessageW(s_bar, PBM_SETRANGE32, 0, 1000);
        s_status = make(L"STATIC", L"Pick a folder and your discs. You can also drop the disc images on this window.", SS_ENDELLIPSIS | SS_NOPREFIX, 0, 20, 340, 600, 18, 0, font);
        s_go = make(L"BUTTON", L"Install", WS_TABSTOP | BS_OWNERDRAW, 0, 516, 374, 104, 32, kGo, font);
        DragAcceptFiles(s_window, TRUE);
        enable();
    }

    LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
    {
        switch (m)
        {
        case WM_CREATE:
            s_window = h;
            build();
            return 0;
        case WM_COMMAND:
            if (const int id = LOWORD(w); id >= kBrowse && id < kBrowse + kRows)
            {
                const int row = id - kBrowse;
                const std::wstring got = pick(row == kFolder, row == kFolder ? L"Guitar Hero Classic X folder" : kNames[row - 1]);
                if (!got.empty() && row == kFolder)
                    show(kFolder, got);
                else if (!got.empty())
                    take(got, row);
                enable();
            }
            else if (id == kGo && !s_working)
                start();
            else if (id == kGo)
            {
                s_job->stop = true;
                EnableWindow(s_go, FALSE);
            }
            else if (HIWORD(w) == EN_CHANGE && s_go)
                enable();
            return 0;
        case WM_DROPFILES:
        {
            const HDROP drop = reinterpret_cast<HDROP>(w);
            wchar_t name[32768];
            for (UINT i = 0; !s_working && i < DragQueryFileW(drop, 0xffffffffu, nullptr, 0); ++i)
                if (DragQueryFileW(drop, i, name, 32768))
                {
                    if (GetFileAttributesW(name) & FILE_ATTRIBUTE_DIRECTORY)
                        show(kFolder, name);
                    else
                        take(name, -1);
                }
            DragFinish(drop);
            return 0;
        }
        case WM_TIMER:
            if (s_working)
            {
                SendMessageW(s_bar, PBM_SETPOS, static_cast<WPARAM>(s_job->done.load()), 0);
                if (const std::wstring now = s_job->text(); now != textOf(s_status))
                    SetWindowTextW(s_status, now.c_str());
            }
            return 0;
        case kFinished:
            finished();
            return 0;
        case WM_CTLCOLOREDIT:
        case WM_CTLCOLORSTATIC:
        {
            const int id = GetDlgCtrlID(reinterpret_cast<HWND>(l));
            const bool path = id >= kPath && id < kPath + kRows; // one that is read-only asks as a static
            SetTextColor(reinterpret_cast<HDC>(w), kInk);
            SetBkColor(reinterpret_cast<HDC>(w), path ? kField : kBack);
            return reinterpret_cast<LRESULT>(path ? s_field : s_back);
        }
        case WM_DRAWITEM:
            button(*reinterpret_cast<const DRAWITEMSTRUCT *>(l));
            return TRUE;
        case WM_PAINT:
        {
            PAINTSTRUCT p;
            frames(BeginPaint(h, &p));
            EndPaint(h, &p);
            return 0;
        }
        case WM_CLOSE:
            if (!s_working)
                DestroyWindow(h);
            else if (MessageBoxW(h, L"Stop before it is finished?", L"Guitar Hero Classic X", MB_YESNO | MB_ICONQUESTION) == IDYES)
            {
                s_close = true;
                if (s_working)
                    s_job->stop = true;
                else
                    DestroyWindow(h);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        }
        return DefWindowProcW(h, m, w, l);
    }

    int withoutWindow(int count, wchar_t **a)
    {
        static std::ofstream log;
        if (count > 7)
        {
            log.open(std::filesystem::path(a[7]));
            std::cerr.rdbuf(log.rdbuf());
        }
        Job job;
        job.to = a[2];
        for (int d = 0; d < kDiscs; ++d)
            job.disc[d] = a[3 + d];
        job.program = beside();
        std::atomic<bool> over{false};
        std::thread watch([&]
        {
            const ULONGLONG from = GetTickCount64();
            std::wstring last;
            while (!over)
            {
                if (const std::wstring now = job.text(); now != last)
                    std::cerr << (GetTickCount64() - from) / 1000 << " s, " << job.done / 10 << "%: " << std::string(now.begin(), now.end()) << std::endl, last = now;
                Sleep(50);
            }
        });
        const std::wstring wrong = run(job);
        over = true;
        watch.join();
        std::cerr << (wrong.empty() ? "READY" : "FAILED: " + std::string(wrong.begin(), wrong.end())) << std::endl;
        return wrong.empty() ? 0 : 1;
    }

    void photograph(const wchar_t *path)
    {
        RECT r;
        GetWindowRect(s_window, &r);
        const int w = r.right - r.left, h = r.bottom - r.top;
        const HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
        BITMAPINFO info{};
        info.bmiHeader = {sizeof(BITMAPINFOHEADER), w, h, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
        void *dots = nullptr;
        const HBITMAP picture = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &dots, nullptr, 0);
        SelectObject(dc, picture);
        // Off every screen, never activated: a window has to be drawn to be printed.
        SetWindowPos(s_window, nullptr, -32000, -32000, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        RedrawWindow(s_window, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW | RDW_ALLCHILDREN | RDW_ERASE);
        PrintWindow(s_window, dc, 2);
        GdiFlush();
        BITMAPFILEHEADER head{0x4d42, static_cast<DWORD>(sizeof head + sizeof info.bmiHeader + size_t(w) * h * 4u), 0, 0, sizeof head + sizeof info.bmiHeader};
        std::ofstream out(std::filesystem::path(path), std::ios::binary);
        out.write(reinterpret_cast<char *>(&head), sizeof head);
        out.write(reinterpret_cast<char *>(&info.bmiHeader), sizeof info.bmiHeader);
        out.write(static_cast<char *>(dots), static_cast<std::streamsize>(size_t(w) * h * 4u));
    }
}

int WINAPI wWinMain(HINSTANCE self, HINSTANCE, PWSTR, int)
{
    int count = 0;
    wchar_t **a = CommandLineToArgvW(GetCommandLineW(), &count);
    const std::wstring verb = count > 1 ? a[1] : L"";
    if (verb == L"--prepare" && count > 6)
        return withoutWindow(count, a);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const INITCOMMONCONTROLSEX controls{sizeof controls, ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    s_dpi = GetDpiForSystem();
    s_back = CreateSolidBrush(kBack);
    s_field = CreateSolidBrush(kField);
    WNDCLASSEXW c{};
    c.cbSize = sizeof c;
    c.lpfnWndProc = proc;
    c.hInstance = self;
    c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    c.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    c.hbrBackground = s_back;
    c.lpszClassName = L"GHClassicXInstaller";
    RegisterClassExW(&c);
    constexpr DWORD kStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
    RECT r{0, 0, px(kWide), px(kTall)};
    AdjustWindowRectExForDpi(&r, kStyle, FALSE, 0, s_dpi);
    CreateWindowExW(0, c.lpszClassName, L"Guitar Hero Classic X Installer", kStyle, CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left,
                    r.bottom - r.top, nullptr, nullptr, self, nullptr);
    if (!s_window)
        return 1;
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(s_window, 20, &dark, sizeof dark); // DWMWA_USE_IMMERSIVE_DARK_MODE: the title bar
    const int from = verb == L"--picture" ? 3 : 2;
    if (verb == L"--again" || verb == L"--picture")
        for (int i = 0; i < kRows && from + i < count; ++i)
            show(i, a[from + i]);
    if (verb == L"--picture")
    {
        if (count < 3)
            return 1;
        if (count > from + kRows) // as it looks that many thousandths of the way
        {
            s_working = true;
            enable();
            SendMessageW(s_bar, PBM_SETPOS, static_cast<WPARAM>(_wtoi(a[from + kRows])), 0);
            SetWindowTextW(s_status, L"Converting Guitar Hero: venues");
        }
        photograph(a[2]);
        return 0;
    }
    ShowWindow(s_window, SW_SHOWNORMAL);
    for (MSG m; GetMessageW(&m, nullptr, 0, 0) > 0;)
        if (!IsDialogMessageW(s_window, &m))
        {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    return 0;
}
