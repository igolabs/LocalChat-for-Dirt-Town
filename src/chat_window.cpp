// Chat Window for the Dirt Town Mod Loader: a small text chat for the players in a hosted game.
//
// Who is in the session: the game opens one Steam connection for each player it is linked with. The mod watches the
// game's own calls to four Steam functions (dial a player, accept a player, get a player's messages, close a link) by putting its functions in
// the game's import table. It changes nothing about those calls, no game code is written and no address of one game
// build is used. The messages go over Steam's own messages service, on a channel of their own, beside the game's
// connection. When nothing of this is found, the mod does nothing.
#include "paper.h"
#include "core.h"
#include <ctime>

static const char* const MOD = "chat_window";
static const MLApi* ml = nullptr;

// ---------------------------------------------------------------- Steam (flat API, looked up in the game's steam_api64.dll)
namespace steam {
constexpr int kChannel = 0x44544357;                      // "DTCW"
constexpr int kSteamId = 16;                              // k_ESteamNetworkingIdentityType_SteamID
#pragma pack(push, 1)
struct Identity { int type; int size; union { uint64_t id; char raw[128]; }; };
#pragma pack(pop)
static_assert(sizeof(Identity) == 136);
struct Message { void* data; int size; uint32_t conn; Identity peer; };        // the first fields of SteamNetworkingMessage_t
static_assert(offsetof(Message, peer) == 16);

typedef uint32_t(__cdecl* ConnectFn)(void*, const Identity*, int, int, const void*);
typedef int(__cdecl* AcceptFn)(void*, uint32_t);
typedef bool(__cdecl* CloseFn)(void*, uint32_t, int, const char*, bool);
typedef int(__cdecl* PollFn)(void*, uint32_t, void**, int);
typedef bool(__cdecl* InfoFn)(void*, uint32_t, void*);
typedef void*(__cdecl* GetFn)();
static ConnectFn oConnect; static AcceptFn oAccept; static CloseFn oClose; static PollFn oPoll; static InfoFn info;
static GetFn getMessages, getUser, getFriends;
static uint64_t(__cdecl* getId)(void*);
static const char*(__cdecl* getName)(void*);
static int(__cdecl* sendTo)(void*, const Identity*, const void*, uint32_t, int, int);
static int(__cdecl* receive)(void*, int, Message**, int);
static bool(__cdecl* acceptSession)(void*, const Identity*);
static void(__cdecl* release)(Message*);

static SRWLOCK lock = SRWLOCK_INIT;
struct Link { uint32_t conn; uint64_t id; };
static Link links[64]; static int nlinks;

static Identity Who(uint64_t id) { Identity i{}; i.type = kSteamId; i.size = 8; i.id = id; return i; }
static void AddLink(uint32_t conn, uint64_t id) {
    if (!conn || !id) return;
    AcquireSRWLockExclusive(&lock);
    int at = 0; while (at < nlinks && links[at].conn != conn) at++;
    if (at < 64) { links[at] = { conn, id }; if (at == nlinks) nlinks++; }
    ReleaseSRWLockExclusive(&lock);
}
// a connection the mod has not seen: ask Steam who is at the other end
static void Learn(void* self, uint32_t conn) {
    alignas(16) char b[2048] = {};                        // SteamNetConnectionInfo_t: the other side's identity comes first
    if (info(self, conn, b)) { auto i = (const Identity*)b; if (i->type == kSteamId) AddLink(conn, i->id); }
}
static uint32_t __cdecl Connect(void* self, const Identity* to, int port, int n, const void* opt) {
    uint32_t c = oConnect(self, to, port, n, opt);
    if (to && to->type == kSteamId) AddLink(c, to->id);
    return c;
}
static int __cdecl Accept(void* self, uint32_t conn) {
    int r = oAccept(self, conn);
    if (r == 1) Learn(self, conn);                        // k_EResultOK
    return r;
}
// The game asks every open connection for its messages, over and over. So a link made before this mod was in (an
// invite that starts the game, a slow first start) is found here.
static int __cdecl Poll(void* self, uint32_t conn, void** out, int max) {
    bool known = false;
    AcquireSRWLockShared(&lock);
    for (int i = 0; i < nlinks; i++) known |= links[i].conn == conn;
    ReleaseSRWLockShared(&lock);
    if (!known && conn) Learn(self, conn);
    return oPoll(self, conn, out, max);
}
static bool __cdecl Close(void* self, uint32_t conn, int why, const char* text, bool linger) {
    AcquireSRWLockExclusive(&lock);
    for (int i = 0; i < nlinks; i++) if (links[i].conn == conn) { links[i] = links[--nlinks]; break; }
    ReleaseSRWLockExclusive(&lock);
    return oClose(self, conn, why, text, linger);
}
static std::vector<uint64_t> Linked() {
    std::vector<uint64_t> v;
    AcquireSRWLockShared(&lock);
    for (int i = 0; i < nlinks; i++) { bool have = false; for (auto x : v) have |= x == links[i].id; if (!have) v.push_back(links[i].id); }
    ReleaseSRWLockShared(&lock);
    return v;
}

// the game's import slot for a Steam function
static void** Slot(const char* fn) {
    auto base = (uint8_t*)GetModuleHandleW(nullptr);
    auto nt = (IMAGE_NT_HEADERS64*)(base + ((IMAGE_DOS_HEADER*)base)->e_lfanew);
    auto dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress) return nullptr;
    for (auto d = (IMAGE_IMPORT_DESCRIPTOR*)(base + dir.VirtualAddress); d->Name; d++) {
        if (_stricmp((const char*)base + d->Name, "steam_api64.dll") || !d->OriginalFirstThunk) continue;
        auto name = (IMAGE_THUNK_DATA64*)(base + d->OriginalFirstThunk);
        auto addr = (IMAGE_THUNK_DATA64*)(base + d->FirstThunk);
        for (; name->u1.AddressOfData; name++, addr++) {
            if (name->u1.Ordinal & IMAGE_ORDINAL_FLAG64) continue;
            if (!strcmp((const char*)((IMAGE_IMPORT_BY_NAME*)(base + name->u1.AddressOfData))->Name, fn)) return (void**)&addr->u1.Function;
        }
    }
    return nullptr;
}
static bool Put(void** slot, void* fn) {
    DWORD was;
    if (!VirtualProtect(slot, sizeof(void*), PAGE_READWRITE, &was)) return false;
    InterlockedExchangePointer(slot, fn);
    VirtualProtect(slot, sizeof(void*), was, &was);
    return true;
}
static void **sConnect, **sAccept, **sClose, **sPoll;
template <class T> static bool Find(HMODULE h, T& f, const char* name) {
    f = (T)(void*)GetProcAddress(h, name);
    if (!f) ml->Log(MOD, "Steam function %s is missing", name);
    return f != nullptr;
}
static bool Start() {
    HMODULE h = GetModuleHandleW(L"steam_api64.dll");
    if (!h) { ml->Log(MOD, "steam_api64.dll is not loaded"); return false; }
    bool ok = Find(h, getMessages, "SteamAPI_SteamNetworkingMessages_SteamAPI_v002");
    ok &= Find(h, getUser, "SteamAPI_SteamUser_v023");
    ok &= Find(h, getFriends, "SteamAPI_SteamFriends_v017");
    ok &= Find(h, getId, "SteamAPI_ISteamUser_GetSteamID");
    ok &= Find(h, getName, "SteamAPI_ISteamFriends_GetPersonaName");
    ok &= Find(h, sendTo, "SteamAPI_ISteamNetworkingMessages_SendMessageToUser");
    ok &= Find(h, receive, "SteamAPI_ISteamNetworkingMessages_ReceiveMessagesOnChannel");
    ok &= Find(h, acceptSession, "SteamAPI_ISteamNetworkingMessages_AcceptSessionWithUser");
    ok &= Find(h, release, "SteamAPI_SteamNetworkingMessage_t_Release");
    ok &= Find(h, info, "SteamAPI_ISteamNetworkingSockets_GetConnectionInfo");
    if (!ok) return false;
    sConnect = Slot("SteamAPI_ISteamNetworkingSockets_ConnectP2P");
    sAccept = Slot("SteamAPI_ISteamNetworkingSockets_AcceptConnection");
    sClose = Slot("SteamAPI_ISteamNetworkingSockets_CloseConnection");
    sPoll = Slot("SteamAPI_ISteamNetworkingSockets_ReceiveMessagesOnConnection");      // may be missing: then links count from the start of the mod
    if (!sConnect || !sAccept || !sClose) { ml->Log(MOD, "this game build does not use Steam connections the way the mod knows"); return false; }
    oConnect = (ConnectFn)*sConnect; oAccept = (AcceptFn)*sAccept; oClose = (CloseFn)*sClose;
    if (sPoll) { oPoll = (PollFn)*sPoll; if (!Put(sPoll, (void*)&Poll)) sPoll = nullptr; }
    return Put(sClose, (void*)&Close) && Put(sAccept, (void*)&Accept) && Put(sConnect, (void*)&Connect);
}
}  // namespace steam

// ---------------------------------------------------------------- the keyboard while typing
// The game reads its controls from the window's key messages. While the chat is typing they stop here and go to the
// text box instead, so W types a W and does not drive. A key held from before still reaches the game when it is let go.
namespace keys {
struct Event { UINT msg; WPARAM w; bool ctrl, shift, alt; };
static SRWLOCK lock = SRWLOCK_INIT;
static std::vector<Event> queue;
static bool mine[256];                                    // went down while typing: the game never hears of it
static volatile bool typing; static volatile bool escape, lost;
static volatile ULONGLONG lastFrame;
static HWND window; static WNDPROC next; static bool charMine, charDrop;

static LRESULT CALLBACK Proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    // no frames (a loading screen, the main menu): never keep the keyboard
    const bool on = typing && GetTickCount64() - lastFrame < 1000;
    const unsigned vk = (unsigned)w & 255;
    if (m == WM_KEYDOWN || m == WM_KEYUP) {
        const bool down = m == WM_KEYDOWN, repeat = down && (l & (1 << 30));
        if (down) {
            if (repeat ? mine[vk] : on) {
                mine[vk] = true; charMine = on; charDrop = true;
                if (on && vk == VK_ESCAPE) escape = true;
                else if (on) {
                    AcquireSRWLockExclusive(&lock);
                    if (queue.size() < 256) queue.push_back({ m, w, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_MENU) < 0 });
                    ReleaseSRWLockExclusive(&lock);
                }
                return 0;
            }
            charMine = false; charDrop = on;
            if (on) return 0;                             // the repeat of a key held since before: not text, not a control
        } else if (mine[vk]) {
            mine[vk] = false;
            AcquireSRWLockExclusive(&lock);
            queue.push_back({ m, w, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0, GetKeyState(VK_MENU) < 0 });
            ReleaseSRWLockExclusive(&lock);
            return 0;
        }
    } else if (m == WM_CHAR || m == WM_DEADCHAR) {
        if (charDrop || on) {
            if (charMine && on && m == WM_CHAR && w >= 32 && w != 127) {
                AcquireSRWLockExclusive(&lock);
                if (queue.size() < 256) queue.push_back({ m, w, false, false, false });
                ReleaseSRWLockExclusive(&lock);
            }
            return 0;
        }
    } else if (m == WM_KILLFOCUS) {
        lost = true; memset(mine, 0, sizeof mine); charMine = charDrop = false;
    }
    return CallWindowProcW(next, h, m, w, l);
}
static bool Hook() {
    if (window && IsWindow(window)) return true;
    HWND h = (HWND)ImGui::GetMainViewport()->PlatformHandleRaw;
    if (!h || !IsWindow(h)) h = GetForegroundWindow();
    DWORD pid = 0;
    if (!h || !GetWindowThreadProcessId(h, &pid) || pid != GetCurrentProcessId()) return false;
    next = (WNDPROC)GetWindowLongPtrW(h, GWLP_WNDPROC);
    if (!next || !SetWindowLongPtrW(h, GWLP_WNDPROC, (LONG_PTR)&Proc)) return false;
    window = h;
    return true;
}
static ImGuiKey Key(WPARAM vk) {
    switch (vk) {
    case VK_LEFT: return ImGuiKey_LeftArrow;   case VK_RIGHT: return ImGuiKey_RightArrow;
    case VK_HOME: return ImGuiKey_Home;        case VK_END: return ImGuiKey_End;
    case VK_BACK: return ImGuiKey_Backspace;   case VK_DELETE: return ImGuiKey_Delete;
    case VK_RETURN: return ImGuiKey_Enter;
    case 'A': return ImGuiKey_A; case 'C': return ImGuiKey_C; case 'V': return ImGuiKey_V;
    case 'X': return ImGuiKey_X; case 'Y': return ImGuiKey_Y; case 'Z': return ImGuiKey_Z;
    }
    return ImGuiKey_None;
}
static void Feed() {                                      // the queued keys into Dear ImGui, for its next frame
    std::vector<Event> q;
    AcquireSRWLockExclusive(&lock); q.swap(queue); ReleaseSRWLockExclusive(&lock);
    ImGuiIO& io = ImGui::GetIO();
    for (auto& e : q) {
        if (e.msg == WM_CHAR) { if (typing) io.AddInputCharacterUTF16((ImWchar16)e.w); continue; }
        if (typing || e.msg == WM_KEYUP) {
            io.AddKeyEvent(ImGuiMod_Ctrl, typing && e.ctrl && !e.alt); io.AddKeyEvent(ImGuiMod_Shift, typing && e.shift);
            if (ImGuiKey k = Key(e.w)) io.AddKeyEvent(k, e.msg == WM_KEYDOWN);
        }
    }
}
static void Stop() {                                      // nothing may stay down in Dear ImGui
    ImGuiIO& io = ImGui::GetIO();
    for (WPARAM v : { VK_LEFT, VK_RIGHT, VK_HOME, VK_END, VK_BACK, VK_DELETE, VK_RETURN, (int)'A', (int)'C', (int)'V', (int)'X', (int)'Y', (int)'Z' }) io.AddKeyEvent(Key(v), false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false); io.AddKeyEvent(ImGuiMod_Shift, false);
}
static void Unhook() {
    if (window && IsWindow(window) && (WNDPROC)GetWindowLongPtrW(window, GWLP_WNDPROC) == &Proc) SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)next);
    window = nullptr;
}
}  // namespace keys

// ---------------------------------------------------------------- the window
static chat::Chat g_chat;
static bool g_open, g_focus, g_ready, g_placed;
static char g_text[chat::kMaxText + 1];
static unsigned g_seenLines, g_unread;
static ImVec2 g_pos, g_size;
static ULONGLONG g_hint; static char g_hintText[96];

static bool On(const char* name) { char b[16] = ""; ml->Setting(MOD, name, b, sizeof b); return !_stricmp(b, "true") || !_stricmp(b, "on") || !strcmp(b, "1"); }

static void Typing(bool on) {
    if (on == keys::typing) return;
    if (on) { if (!keys::Hook()) { ml->Toast("Chat: the game's window was not found"); return; } keys::escape = keys::lost = false; g_focus = true; }
    keys::typing = on;
    ml->FreeMouse(MOD, on);
    if (!on) { g_hint = 0; keys::Stop(); ImGui::ClearActiveID(); }
}
static void Hint(const char* t) { snprintf(g_hintText, sizeof g_hintText, "%s", t); g_hint = GetTickCount64() + 5000; }

static void Network(ULONGLONG now) {
    void* net = steam::getMessages();
    if (!net) return;
    if (!g_chat.Id()) {
        void *u = steam::getUser(), *f = steam::getFriends();
        if (!u || !f) return;
        uint64_t id = steam::getId(u);
        const char* n = steam::getName(f);
        if (!id) return;
        g_chat.Me(id, n ? n : "Player", (uint32_t)((uint64_t)time(nullptr) * 16));
        g_chat.send = [](uint64_t to, const std::string& b, bool reliable) {
            void* m = steam::getMessages(); if (!m) return;
            steam::Identity who = steam::Who(to);
            steam::acceptSession(m, &who);                // the other side may have written first: only players the game is linked with
            steam::sendTo(m, &who, b.data(), (uint32_t)b.size(), (reliable ? 8 : 0) | 32, steam::kChannel);
            // 8: reliable. 32: reopen the session when it broke, as it does while the other player's game is still loading
        };
        g_chat.arrived = [](const chat::Line& l) {
            if (g_open) return;
            g_unread++;
            if (!On("note when closed")) return;
            std::string t = l.name + ": " + l.text;
            if (t.size() > 110) { size_t n = 107; while (n && ((unsigned char)t[n] & 0xC0) == 0x80) n--; t = t.substr(0, n) + "..."; }
            ml->Toast(t.c_str());
        };
    }
    g_chat.Links(steam::Linked(), now);
    static int told = -1, toldLinks = -1;                 // for modloader.log, when somebody can't chat
    if (told != g_chat.InChat() || toldLinks != g_chat.Linked()) {
        told = g_chat.InChat(); toldLinks = g_chat.Linked();
        ml->Log(MOD, "linked with %d player(s), %d in the chat", toldLinks, told);
    }
    steam::Message* m[32];
    for (int round = 0; round < 4; round++) {
        int n = steam::receive(net, steam::kChannel, m, 32);
        for (int i = 0; i < n; i++) {
            if (m[i]->data && m[i]->size > 0 && m[i]->peer.type == steam::kSteamId) g_chat.Receive(m[i]->peer.id, m[i]->data, (size_t)m[i]->size, now);
            steam::release(m[i]);
        }
        if (n < 32) break;
    }
    g_chat.Tick(now);
}

static void Status(char* out, size_t n) {
    int in = g_chat.InChat(), linked = g_chat.Linked();
    if (in) snprintf(out, n, "%d other%s in the chat", in, in == 1 ? "" : "s");
    else if (linked) snprintf(out, n, "Nobody else here has this mod yet");
    else snprintf(out, n, ml->version >= 5 && ml->Session(nullptr) ? "Waiting for players" : "Not in a hosted game");
}

static void Draw() {
    const float k = paper::S();
    const ImVec2 disp = ImGui::GetMainViewport()->Size, org = ImGui::GetMainViewport()->Pos;
    if (!g_placed) {
        g_placed = true;
        g_size = ImVec2(360 * k, 230 * k); g_pos = ImVec2(20 * k, disp.y * 0.42f);
        char b[96] = ""; float x, y, w, h;
        ml->Setting(MOD, "window", b, sizeof b);
        if (sscanf(b, "%f %f %f %f", &x, &y, &w, &h) == 4 && w > 50 && h > 50 && w < 10000 && h < 10000) { g_pos = ImVec2(x, y); g_size = ImVec2(w, h); }
        ImGui::SetNextWindowPos(ImVec2(org.x + g_pos.x, org.y + g_pos.y), ImGuiCond_Always); ImGui::SetNextWindowSize(g_size, ImGuiCond_Always);
    }
    const bool typing = keys::typing;
    ImGui::SetNextWindowViewport(ImGui::GetMainViewport()->ID);
    ImGui::SetNextWindowSizeConstraints(ImVec2(240 * k, 150 * k), ImVec2(disp.x * 0.8f, disp.y * 0.8f));
    ImGuiWindowFlags fl = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                          ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing;
    if (!typing) fl |= ImGuiWindowFlags_NoInputs;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12 * k, 9 * k));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6 * k, 4 * k));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(7 * k, 5 * k));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 9 * k);
    ImGui::PushStyleColor(ImGuiCol_Text, paper::kInk);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, paper::kMuted);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, 0); ImGui::PushStyleColor(ImGuiCol_ChildBg, 0); ImGui::PushStyleColor(ImGuiCol_Border, 0);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, IM_COL32(250, 241, 205, 255));
    ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, IM_COL32(178, 59, 40, 90));
    ImGui::PushStyleColor(ImGuiCol_InputTextCursor, paper::kInk);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, 0); ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, IM_COL32(112, 98, 62, 130));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, IM_COL32(112, 98, 62, 190)); ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, paper::kMuted);
    ImGui::PushStyleColor(ImGuiCol_ResizeGrip, IM_COL32(112, 98, 62, 110)); ImGui::PushStyleColor(ImGuiCol_ResizeGripHovered, paper::kMuted); ImGui::PushStyleColor(ImGuiCol_ResizeGripActive, paper::kInk);
    bool close = false, sent = false;
    if (ImGui::Begin("##dt_chat_window", nullptr, fl)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
        dl->PushClipRectFullScreen(); paper::Paper(dl, wp, ImVec2(wp.x + ws.x, wp.y + ws.y)); dl->PopClipRect();
        // the heading: drag it to move the window, the red X closes it
        const float headH = 24 * k, x = 15 * k;
        ImVec2 p = ImGui::GetCursorScreenPos(); const float full = ImGui::GetContentRegionAvail().x;
        ImGui::InvisibleButton("##drag", ImVec2(full - x - 8 * k, headH));
        if (ImGui::IsItemHovered() || ImGui::IsItemActive()) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
        if (ImGui::IsItemActive() && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 0)) { ImVec2 d = ImGui::GetIO().MouseDelta; ImGui::SetWindowPos(ImVec2(wp.x + d.x, wp.y + d.y)); }
        float tw;
        { paper::Font f(paper::fBlack, 18); dl->AddText(ImVec2(p.x, p.y), paper::kInk, "CHAT"); tw = ImGui::CalcTextSize("CHAT").x; }
        { char st[64]; Status(st, sizeof st); paper::Font f(paper::fLabel, paper::kSmall);
          dl->PushClipRect(p, ImVec2(p.x + full - x - 8 * k, p.y + headH), true); dl->AddText(ImVec2(p.x + tw + 10 * k, p.y + 5 * k), paper::kMuted, st); dl->PopClipRect(); }
        if (typing) {
            ImVec2 a(p.x + full - x, p.y + 3 * k);
            ImGui::SetCursorScreenPos(ImVec2(a.x - 4 * k, a.y - 4 * k));
            close = ImGui::InvisibleButton("##close", ImVec2(x + 8 * k, x + 8 * k));
            const float in = ImGui::IsItemHovered() ? 0 : 1.5f * k;
            dl->AddLine(ImVec2(a.x + in, a.y + in), ImVec2(a.x + x - in, a.y + x - in), paper::kRed, 3 * k);
            dl->AddLine(ImVec2(a.x + x - in, a.y + in), ImVec2(a.x + in, a.y + x - in), paper::kRed, 3 * k);
        }
        ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + headH));
        paper::Rule();
        // the messages
        const float boxH = 30 * k;
        if (ImGui::BeginChild("##lines", ImVec2(0, ImGui::GetContentRegionAvail().y - boxH - 6 * k), 0, ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove | (typing ? 0 : ImGuiWindowFlags_NoInputs))) {
            const bool atEnd = ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 4;
            if (g_chat.lines.empty()) paper::Note("Messages from the players in your game show here. Everyone who wants to chat needs this mod.");
            for (auto& l : g_chat.lines) {
                if (l.note) { paper::Note(l.text.c_str()); continue; }
                { paper::Font f(paper::fBold, 15); ImGui::PushStyleColor(ImGuiCol_Text, l.mine ? paper::kMuted : paper::kRed);
                  ImGui::TextUnformatted(l.name.c_str()); ImGui::PopStyleColor(); }
                // beside a short name, under a long one
                if (ImGui::GetItemRectSize().x < full * 0.4f) ImGui::SameLine(0, 7 * k);
                { paper::Font f(paper::fLabel, 15); ImGui::PushTextWrapPos(0); ImGui::TextUnformatted(l.text.c_str()); ImGui::PopTextWrapPos(); }
            }
            if (g_seenLines != g_chat.added) { if (atEnd || !g_chat.lines.empty() && g_chat.lines.back().mine) ImGui::SetScrollHereY(1.0f); g_seenLines = g_chat.added; }
        }
        ImGui::EndChild();
        // the text box
        ImVec2 b = ImGui::GetCursorScreenPos(); b.y = wp.y + ws.y - 9 * k - boxH;
        ImGui::SetCursorScreenPos(b);
        const float bw = full - 8 * k;
        if (typing) {
            paper::Font f(paper::fLabel, 15);
            const ImGuiID id = ImGui::GetID("##say");
            if (g_focus || (ImGui::GetActiveID() != id && !ImGui::IsAnyItemActive() && !ImGui::IsMouseDown(ImGuiMouseButton_Left))) ImGui::SetKeyboardFocusHere();
            g_focus = false;
            ImGui::SetNextItemWidth(bw);
            sent = ImGui::InputTextWithHint("##say", "Enter sends, Esc goes back to the game", g_text, sizeof g_text, ImGuiInputTextFlags_EnterReturnsTrue);
            paper::Frame(dl, ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), paper::Px(1.5f), paper::kInk);
        } else {
            char key[24] = "", t[64]; ml->KeyName(MOD, "chat key", key, sizeof key);
            snprintf(t, sizeof t, "%s to type", key[0] ? key : "(no key set)");
            paper::Font f(paper::fLabel, paper::kSmall);
            dl->AddText(ImVec2(b.x, b.y + 8 * k), paper::kMuted, t);
            ImGui::Dummy(ImVec2(bw, boxH));
        }
        if (GetTickCount64() < g_hint) {                  // why a message did not go
            paper::Font f(paper::fLabel, paper::kSmall); ImVec2 ts = ImGui::CalcTextSize(g_hintText), a(b.x, b.y - ts.y - 9 * k);
            dl->AddRectFilled(a, ImVec2(a.x + ts.x + 12 * k, a.y + ts.y + 6 * k), paper::kInk); dl->AddText(ImVec2(a.x + 6 * k, a.y + 3 * k), paper::kPaper, g_hintText);
        }
        // stay on the screen, and remember the place once the mouse lets go
        ImVec2 now = ImGui::GetWindowPos(), sz = ImGui::GetWindowSize(), in(now.x - org.x, now.y - org.y);
        ImVec2 fix(ImClamp(in.x, 0.0f, ImMax(0.0f, disp.x - sz.x)), ImClamp(in.y, 0.0f, ImMax(0.0f, disp.y - sz.y)));
        if (fix.x != in.x || fix.y != in.y) ImGui::SetWindowPos(ImVec2(org.x + fix.x, org.y + fix.y));
        if (typing && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && (fabsf(fix.x - g_pos.x) + fabsf(fix.y - g_pos.y) + fabsf(sz.x - g_size.x) + fabsf(sz.y - g_size.y)) > 1) {
            g_pos = fix; g_size = sz;
            char s[96]; snprintf(s, sizeof s, "%.0f %.0f %.0f %.0f", fix.x, fix.y, sz.x, sz.y); ml->SetSetting(MOD, "window", s);
        }
    }
    ImGui::End();
    ImGui::PopStyleColor(15); ImGui::PopStyleVar(4);

    if (sent) {
        const bool empty = chat::Clean(g_text, strlen(g_text), chat::kMaxText).empty();
        if (empty) Typing(false);
        else if (g_chat.Say(g_text)) { g_text[0] = 0; g_hint = 0; if (On("keep typing after sending")) g_focus = true; else Typing(false); }
        else { g_focus = true; Hint("Not sent: nobody else is in the chat"); }
    }
    if (close) { Typing(false); g_open = false; }
}

static void OnFrame(uintptr_t site) {
    MLImGui g;
    if (!site || !g_ready || !ml->ImGui(&g)) return;
    const ULONGLONG now = GetTickCount64();
    paper::Begin(g);
    // word wrap's table is made when a context is, and the game's context was not made by this copy of Dear ImGui
    static bool words = false; if (!words) { ImTextInitClassifiers(); words = true; }
    keys::lastFrame = now;
    Network(now);

    const bool pressed = ml->KeyPressed(MOD, "chat key") != 0;
    if (pressed) {
        char n[24] = ""; ml->KeyName(MOD, "chat key", n, sizeof n);
        const bool fkey = n[0] == 'F' && n[1] >= '0' && n[1] <= '9';      // a letter key is text while typing
        if (keys::typing) { if (fkey) { Typing(false); g_open = false; } }
        else if (!ImGui::GetIO().WantTextInput) { g_open = true; g_unread = 0; Typing(true); }
    }
    if (keys::typing && (keys::escape || keys::lost)) Typing(false);
    keys::escape = keys::lost = false;
    keys::Feed();
    if (g_open) Draw();
}

extern "C" __declspec(dllexport) void MLUnload(void) {    // hot reload: everything back as it was
    if (!ml) return;
    keys::typing = false; ml->FreeMouse(MOD, 0); keys::Unhook();
    if (g_ready) {
        if (*steam::sConnect == (void*)&steam::Connect) steam::Put(steam::sConnect, (void*)steam::oConnect);
        if (*steam::sAccept == (void*)&steam::Accept) steam::Put(steam::sAccept, (void*)steam::oAccept);
        if (steam::sPoll && *steam::sPoll == (void*)&steam::Poll) steam::Put(steam::sPoll, (void*)steam::oPoll);
        if (*steam::sClose == (void*)&steam::Close) steam::Put(steam::sClose, (void*)steam::oClose);
    }
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD why, LPVOID) {
    if (why != DLL_PROCESS_ATTACH) return TRUE;
    DisableThreadLibraryCalls(h);
    if (!(ml = MLBind())) return TRUE;
    if (!steam::Start()) { ml->Log(MOD, "off: the chat can't reach other players on this game build"); return TRUE; }
    g_ready = true;
    if (!ml->Subscribe(MOD, ML_FRAME, (void*)&OnFrame)) { ml->Log(MOD, "off: the loader has no frame event on this game build"); return TRUE; }
    char key[24] = ""; ml->KeyName(MOD, "chat key", key, sizeof key);
    ml->Log(MOD, "ready: %s opens the chat", key[0] ? key : "(no key set)");
    return TRUE;
}
