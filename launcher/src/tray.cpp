#include "tray.hpp"
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include <propkey.h>
#include <propvarutil.h>
#include <wrl/client.h>
#include <deque>
#endif

namespace ozld::launcher {

#ifdef _WIN32
namespace {
constexpr const wchar_t* kClass = L"OpenZLDLauncherTray";
constexpr UINT kIcon = WM_APP + 1;
constexpr ULONG_PTR kOrder = 0x4F5A4C44; // « OZLD »
std::wstring wide(const std::string& s) { return from_utf8(s).wstring(); }
void copy(wchar_t* to, size_t size, const std::wstring& from) { wcsncpy_s(to, size, from.c_str(), _TRUNCATE); }
} // namespace

struct Tray::Impl {
    HWND window = nullptr;
    HANDLE single = nullptr;
    UINT restarted = 0; // l'Explorateur a redémarré : l'icône est à remettre
    NOTIFYICONDATAW icon{};
    Games list;
    std::deque<Order> orders;

    void menu() {
        const HMENU m = CreatePopupMenu();
        for (size_t i = 0; i < list.size(); i++) AppendMenuW(m, MF_STRING, 100 + i, wide("Jouer à " + list[i].name).c_str());
        if (!list.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(m, MF_STRING, 1, L"Ouvrir OpenZLD-Launcher");
        AppendMenuW(m, MF_STRING, 2, L"Quitter");
        SetMenuDefaultItem(m, 1, FALSE);
        POINT p{};
        GetCursorPos(&p);
        SetForegroundWindow(window); // sinon le menu resterait ouvert après un clic ailleurs
        const UINT chosen = UINT(TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, window, nullptr));
        PostMessageW(window, WM_NULL, 0, 0);
        DestroyMenu(m);
        if (chosen == 1) orders.push_back({Order::Show, {}});
        if (chosen == 2) orders.push_back({Order::Quit, {}});
        if (chosen >= 100 && chosen - 100 < list.size()) orders.push_back({Order::Play, list[chosen - 100].id});
    }

    static LRESULT CALLBACK receive(HWND w, UINT message, WPARAM a, LPARAM b) {
        auto* me = reinterpret_cast<Impl*>(GetWindowLongPtrW(w, GWLP_USERDATA));
        if (!me) return DefWindowProcW(w, message, a, b);
        if (message == kIcon) {
            if (LOWORD(b) == WM_LBUTTONUP || LOWORD(b) == NIN_BALLOONUSERCLICK) me->orders.push_back({Order::Show, {}});
            if (LOWORD(b) == WM_RBUTTONUP) me->menu();
            return 0;
        }
        if (message == WM_COPYDATA) {
            const auto* data = reinterpret_cast<const COPYDATASTRUCT*>(b);
            if (data->dwData != kOrder || data->cbData > 64) return FALSE;
            const std::string id(static_cast<const char*>(data->lpData), data->cbData);
            me->orders.push_back({id.empty() ? Order::Show : Order::Play, id});
            return TRUE;
        }
        if (message == me->restarted) return Shell_NotifyIconW(NIM_ADD, &me->icon), 0;
        return DefWindowProcW(w, message, a, b);
    }
};

Tray::Tray() : impl_(new Impl) {
    const HINSTANCE self = GetModuleHandleW(nullptr);
    impl_->single = CreateMutexW(nullptr, FALSE, kClass);
    impl_->restarted = RegisterWindowMessageW(L"TaskbarCreated");
    WNDCLASSW c{};
    c.lpfnWndProc = Impl::receive, c.hInstance = self, c.lpszClassName = kClass;
    RegisterClassW(&c);
    impl_->window = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"OpenZLD-Launcher", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, self, nullptr);
    if (!impl_->window) return;
    SetWindowLongPtrW(impl_->window, GWLP_USERDATA, LONG_PTR(impl_.get()));
    auto& i = impl_->icon;
    i.cbSize = sizeof(i), i.hWnd = impl_->window, i.uID = 1, i.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP, i.uCallbackMessage = kIcon;
    i.hIcon = static_cast<HICON>(LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0));
    copy(i.szTip, std::size(i.szTip), L"OpenZLD-Launcher");
    Shell_NotifyIconW(NIM_ADD, &i);
}

Tray::~Tray() {
    if (impl_->window) Shell_NotifyIconW(NIM_DELETE, &impl_->icon), DestroyWindow(impl_->window);
    if (impl_->icon.hIcon) DestroyIcon(impl_->icon.hIcon);
    if (impl_->single) CloseHandle(impl_->single);
}

void Tray::games(const Games& list) {
    if (list == impl_->list) return;
    impl_->list = list;
    // Windows interdit à un programme de s'épingler lui-même ; une fois épinglé par l'utilisateur, son clic droit propose ces jeux.
    using Microsoft::WRL::ComPtr;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    [&] {
        ComPtr<ICustomDestinationList> jump;
        ComPtr<IObjectArray> removed, tasks;
        ComPtr<IObjectCollection> all;
        UINT slots = 0;
        if (FAILED(CoCreateInstance(CLSID_DestinationList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&jump)))) return;
        if (list.empty()) { jump->DeleteList(nullptr); return; }
        if (FAILED(jump->BeginList(&slots, IID_PPV_ARGS(&removed)))) return;
        if (FAILED(CoCreateInstance(CLSID_EnumerableObjectCollection, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&all)))) return;
        wchar_t exe[MAX_PATH * 4]{};
        GetModuleFileNameW(nullptr, exe, DWORD(std::size(exe)));
        for (auto& [id, name, program] : list) {
            ComPtr<IShellLinkW> link;
            ComPtr<IPropertyStore> about;
            if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link)))) return;
            link->SetPath(exe), link->SetArguments(wide("--play " + id).c_str()), link->SetIconLocation(program.c_str(), 0);
            PROPVARIANT title;
            if (FAILED(link.As(&about)) || FAILED(InitPropVariantFromString(wide("Jouer à " + name).c_str(), &title))) return;
            about->SetValue(PKEY_Title, title), about->Commit();
            PropVariantClear(&title);
            all->AddObject(link.Get());
        }
        if (SUCCEEDED(all.As(&tasks)) && SUCCEEDED(jump->AddUserTasks(tasks.Get()))) jump->CommitList();
    }();
    if (SUCCEEDED(com)) CoUninitialize();
}

void Tray::notify(const std::string& title, const std::string& text) {
    NOTIFYICONDATAW i = impl_->icon;
    i.uFlags = NIF_INFO, i.dwInfoFlags = NIIF_USER;
    copy(i.szInfoTitle, std::size(i.szInfoTitle), wide(title)), copy(i.szInfo, std::size(i.szInfo), wide(text));
    Shell_NotifyIconW(NIM_MODIFY, &i);
}

std::optional<Tray::Order> Tray::take() { // les messages de la fenêtre sont distribués par SDL_PollEvent, sur le même fil
    if (impl_->orders.empty()) return {};
    const Order o = impl_->orders.front();
    impl_->orders.pop_front();
    return o;
}

bool Tray::supported() { return true; }
void Tray::identify() { SetCurrentProcessExplicitAppUserModelID(L"OpenZLD.Launcher"); }

bool Tray::hand_over(const std::string& play) {
    const HANDLE single = OpenMutexW(SYNCHRONIZE, FALSE, kClass);
    if (!single) return false;
    CloseHandle(single);
    const HWND other = FindWindowW(kClass, nullptr);
    if (!other) return false;
    DWORD process = 0;
    GetWindowThreadProcessId(other, &process);
    AllowSetForegroundWindow(process);
    COPYDATASTRUCT data{kOrder, DWORD(play.size()), const_cast<char*>(play.data())};
    DWORD_PTR answer = 0;
    return SendMessageTimeoutW(other, WM_COPYDATA, 0, LPARAM(&data), SMTO_ABORTIFHUNG, 3000, &answer) && answer;
}
#else
struct Tray::Impl {};
Tray::Tray() = default;
Tray::~Tray() = default;
void Tray::games(const Games&) {}
void Tray::notify(const std::string&, const std::string&) {}
std::optional<Tray::Order> Tray::take() { return {}; }
bool Tray::supported() { return false; }
void Tray::identify() {}
bool Tray::hand_over(const std::string&) { return false; }
#endif

} // namespace ozld::launcher
