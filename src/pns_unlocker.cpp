// pns_unlocker.cpp
// GTA 6 (Scarlett v1.0.2.1 via VODKA) - Permanent Pay 'n' Spray Unlocker for Exclusive Vehicles
// Automatically removes Pay 'n' Spray blocking decorators (0x4B4CB035, 0x45EEBD7D) and trackers
// from exclusive vehicles (e.g. Giorgio Gallo's Penthouse garage cars) when the player enters them.

#include <windows.h>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <atomic>
#include <algorithm>
#include <type_traits>

namespace {

constexpr DWORD kExpectedTimestamp = 0x6AF783D4;
constexpr DWORD kExpectedImageSize = 0x0B06D000;
constexpr std::uintptr_t kRvaPlayerPedId = 0x04504480;
constexpr std::uint8_t kExpectedPedId[8] = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x83};

constexpr std::uint64_t kGetPlayerPed      = 0x2DFE46C8D8A0DAA1ULL;
constexpr std::uint64_t kDoesEntityExist   = 0xD1F0E9882BD42914ULL;
constexpr std::uint64_t kGetVehiclePedIsIn = 0xE5D157829F6B52FEULL;
constexpr std::uint64_t kDecorExist        = 0xCB9B2320262E3240ULL;
constexpr std::uint64_t kDecorRemove       = 0x85F775E2D4580A78ULL;
constexpr std::uint64_t kSetVehicleStolen  = 0x200DA36593CD037EULL;
constexpr std::uint64_t kRemovePart        = 0xBAF45734DD937C4EULL;

// Blocking decorators attached to exclusive vehicles (prevents Pay 'n' Spray service)
constexpr std::uint32_t kBlockedDecors[] = { 0x4B4CB035u, 0x45EEBD7Du };

// Vehicle tracker slot & item hashes
constexpr std::uint32_t kTrackerSlot = 0x8C570222u;
constexpr std::uint32_t kTrackerItems[] = {
    0x8BC8BE8Du, 0x3A402C7Eu, 0xBCD8A25Fu, 0x6CFDDD3Eu, 0x2147F71Cu
};

struct alignas(16) scrGuid {
    std::uint64_t Low{};
    std::uint64_t High{};
    bool IsValid() const noexcept { return Low != 0 || High != 0; }
    bool operator==(const scrGuid& o) const noexcept { return Low == o.Low && High == o.High; }
};
static_assert(sizeof(scrGuid) == 16 && alignof(scrGuid) == 16);

class CallContext {
public:
    static constexpr std::size_t max_argument_slots = 32;
    CallContext() noexcept { reset(); }
    void reset() noexcept {
        arguments_ = argument_slots_;
        return_value_ = return_slots_;
        argument_count_ = 0;
        reserved_ = 0;
        valid_ = true;
        std::memset(argument_slots_, 0, sizeof(argument_slots_));
        std::memset(return_slots_, 0, sizeof(return_slots_));
    }
    template<typename T>
    void push(T value) noexcept {
        if (!valid_) return;
        using V = std::decay_t<T>;
        constexpr std::size_t slots = (sizeof(V) + sizeof(std::uint64_t) - 1) / sizeof(std::uint64_t);
        if (static_cast<std::size_t>(argument_count_) + slots > max_argument_slots) { valid_ = false; return; }
        if constexpr (slots > 1) {
            std::memset(&argument_slots_[argument_count_], 0, slots * sizeof(std::uint64_t));
            std::memcpy(&argument_slots_[argument_count_], &value, sizeof(V));
            argument_count_ += static_cast<std::int32_t>(slots);
        } else if constexpr (std::is_same_v<V, bool>) {
            argument_slots_[argument_count_++] = value ? 1 : 0;
        } else {
            std::uint64_t s = 0;
            std::memcpy(&s, &value, sizeof(V));
            argument_slots_[argument_count_++] = s;
        }
    }
    template<typename T>
    T result() const noexcept {
        if constexpr (std::is_same_v<T, bool>) return *static_cast<const std::uint8_t*>(return_value_) != 0;
        T v{}; std::memcpy(&v, return_value_, sizeof(T)); return v;
    }
private:
    std::uint64_t* arguments_{};
    void* return_value_{};
    std::int32_t argument_count_{};
    std::uint32_t reserved_{};
    bool valid_{true};
    alignas(16) std::uint64_t argument_slots_[max_argument_slots]{};
    alignas(16) std::uint64_t return_slots_[4]{};
};

using NativeHandler = void (*)(CallContext*);
using RawHandler    = void (*)(void*);
struct TrampolinePage {
    std::uint8_t entry[8];
    void* volatile target;
    std::uint8_t original[32];
};

HMODULE g_module = nullptr;
wchar_t g_log_path[MAX_PATH] = L"pns_unlocker.log";
std::uintptr_t g_base = 0;
TrampolinePage* g_page = nullptr;
std::uint8_t* g_handler = nullptr;

NativeHandler g_hGetPed     = nullptr;
NativeHandler g_hExists     = nullptr;
NativeHandler g_hGetVeh     = nullptr;
NativeHandler g_hDecorExist = nullptr;
NativeHandler g_hDecorRem   = nullptr;
NativeHandler g_hSetStolen  = nullptr;
NativeHandler g_hRemovePart = nullptr;

ULONGLONG g_last_check = 0;
scrGuid g_last_cleaned{};
std::atomic<int> g_unlocked_count{0};

void init_log_path() {
    wchar_t mod_path[MAX_PATH]{};
    DWORD n = GetModuleFileNameW(g_module, mod_path, MAX_PATH);
    if (n > 0 && n < MAX_PATH) {
        wchar_t* slash = std::wcsrchr(mod_path, L'\\');
        if (slash) {
            *(slash + 1) = L'\0';
            std::swprintf(g_log_path, MAX_PATH, L"%spns_unlocker.log", mod_path);
            return;
        }
    }
    std::wcscpy(g_log_path, L"pns_unlocker.log");
}

void log_line(const char* msg) {
    FILE* f = nullptr;
    _wfopen_s(&f, g_log_path, L"a");
    if (f) {
        SYSTEMTIME st{};
        GetLocalTime(&st);
        fprintf(f, "[%04d-%02d-%02d %02d:%02d:%02d] %s\n",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, msg);
        fclose(f);
    }
}

std::uintptr_t find_game_base() {
    std::uintptr_t addr = 0;
    MEMORY_BASIC_INFORMATION mbi{};
    HANDLE self = GetCurrentProcess();
    while (VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi))) {
        std::uintptr_t rb = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
        std::uintptr_t nxt = rb + mbi.RegionSize;
        if (nxt <= addr) break;
        if (mbi.State == MEM_COMMIT && mbi.BaseAddress == mbi.AllocationBase &&
            !(mbi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) {
            std::uint8_t page[0x1000];
            SIZE_T rd = 0;
            if (ReadProcessMemory(self, mbi.BaseAddress, page, sizeof(page), &rd) && rd == sizeof(page)) {
                IMAGE_DOS_HEADER dos{};
                std::memcpy(&dos, page, sizeof(dos));
                if (dos.e_magic == IMAGE_DOS_SIGNATURE && dos.e_lfanew > 0 &&
                    static_cast<std::size_t>(dos.e_lfanew) <= sizeof(page) - sizeof(IMAGE_NT_HEADERS64)) {
                    IMAGE_NT_HEADERS64 nt{};
                    std::memcpy(&nt, page + dos.e_lfanew, sizeof(nt));
                    if (nt.Signature == IMAGE_NT_SIGNATURE &&
                        nt.OptionalHeader.Magic == IMAGE_NT_OPTIONAL_HDR64_MAGIC &&
                        nt.FileHeader.TimeDateStamp == kExpectedTimestamp &&
                        nt.OptionalHeader.SizeOfImage == kExpectedImageSize) {
                        return rb;
                    }
                }
            }
        }
        addr = nxt;
    }
    return 0;
}

bool extract_stub_hash(const std::uint8_t* fn, std::uint32_t fn_size,
                       const std::uint8_t* ts, const std::uint8_t* te, std::uint64_t& hash) {
    const std::uint32_t sc = (std::min)(fn_size, 64u);
    for (std::uint32_t i = 0; i + 10 < sc; ++i) {
        if (fn[i] != 0x83 || fn[i + 1] != 0x79 || fn[i + 2] != 0x10 || fn[i + 3] != 0x00) continue;
        const std::uint8_t* target = nullptr;
        for (std::uint32_t j = i + 4; j + 2 <= (std::min)(sc, i + 16); ++j) {
            if (fn[j] == 0x78) { target = fn + j + 2 + static_cast<std::int8_t>(fn[j + 1]); break; }
            if (j + 6 <= sc && fn[j] == 0x0F && fn[j + 1] == 0x88) {
                std::int32_t rel = 0; std::memcpy(&rel, fn + j + 2, 4); target = fn + j + 6 + rel; break;
            }
        }
        if (!target || target < ts || target + 16 > te) return false;
        for (std::uint32_t j = 0; j < 16 && target + j + 10 <= te; ++j) {
            if (target[j] == 0x48 && target[j + 1] >= 0xB8 && target[j + 1] <= 0xBF) {
                std::memcpy(&hash, target + j + 2, 8);
                return hash != 0;
            }
        }
        return false;
    }
    return false;
}

int resolve_natives() {
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(g_base);
    const auto* nt  = reinterpret_cast<const IMAGE_NT_HEADERS64*>(g_base + dos->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    std::uintptr_t ts = 0, te = 0;
    for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i) {
        if (std::memcmp(sec[i].Name, ".text", 5) == 0) {
            ts = g_base + sec[i].VirtualAddress;
            te = ts + sec[i].Misc.VirtualSize;
            break;
        }
    }
    if (!ts) return 0;
    const auto& exc = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
    if (!exc.VirtualAddress || exc.Size < sizeof(RUNTIME_FUNCTION)) return 0;
    const auto* fns = reinterpret_cast<const RUNTIME_FUNCTION*>(g_base + exc.VirtualAddress);
    const std::size_t cnt = exc.Size / sizeof(RUNTIME_FUNCTION);

    int found = 0;
    for (std::size_t i = 0; i < cnt; ++i) {
        if (fns[i].EndAddress <= fns[i].BeginAddress) continue;
        std::uintptr_t a = g_base + fns[i].BeginAddress;
        std::uint32_t len = fns[i].EndAddress - fns[i].BeginAddress;
        if (a < ts || a + len > te) continue;
        std::uint64_t h = 0;
        if (!extract_stub_hash(reinterpret_cast<const std::uint8_t*>(a), len,
                               reinterpret_cast<const std::uint8_t*>(ts),
                               reinterpret_cast<const std::uint8_t*>(te), h)) continue;
        auto fn = reinterpret_cast<NativeHandler>(a);
        if      (h == kGetPlayerPed)      { g_hGetPed     = fn; ++found; }
        else if (h == kDoesEntityExist)   { g_hExists     = fn; ++found; }
        else if (h == kGetVehiclePedIsIn) { g_hGetVeh     = fn; ++found; }
        else if (h == kDecorExist)        { g_hDecorExist = fn; ++found; }
        else if (h == kDecorRemove)       { g_hDecorRem   = fn; ++found; }
        else if (h == kSetVehicleStolen)  { g_hSetStolen  = fn; ++found; }
        else if (h == kRemovePart)        { g_hRemovePart = fn; ++found; }
    }
    return found;
}

bool call_guarded(NativeHandler h, CallContext* ctx) {
    if (!h) return false;
    __try { h(ctx); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
}

template<typename Ret, typename... Args>
Ret invoke_native(NativeHandler h, Args... args) {
    CallContext ctx;
    (ctx.push(args), ...);
    if (!call_guarded(h, &ctx)) {
        if constexpr (!std::is_void_v<Ret>) return Ret{};
        else return;
    }
    if constexpr (!std::is_void_v<Ret>) return ctx.result<Ret>();
}

void detour_ped_id(void* ctx) {
    ULONGLONG now = GetTickCount64();
    if (!g_last_check || (now - g_last_check) >= 1000) {
        g_last_check = now;
        scrGuid ped = invoke_native<scrGuid>(g_hGetPed, std::int32_t{0});
        if (ped.IsValid() && invoke_native<bool>(g_hExists, ped)) {
            scrGuid veh = invoke_native<scrGuid>(g_hGetVeh, ped, false);
            if (veh.IsValid() && invoke_native<bool>(g_hExists, veh)) {
                bool had_block = false;
                for (std::uint32_t dh : kBlockedDecors) {
                    if (invoke_native<bool>(g_hDecorExist, veh, dh)) {
                        invoke_native<bool>(g_hDecorRem, veh, dh);
                        had_block = true;
                    }
                }
                if (had_block || !(veh == g_last_cleaned)) {
                    if (had_block) {
                        if (g_hRemovePart) {
                            for (std::uint32_t item : kTrackerItems) {
                                invoke_native<void>(g_hRemovePart, veh, std::uint64_t{item});
                            }
                            invoke_native<void>(g_hRemovePart, veh, std::uint64_t{kTrackerSlot});
                        }
                        if (g_hSetStolen) invoke_native<void>(g_hSetStolen, veh, false);
                        int n = g_unlocked_count.fetch_add(1) + 1;
                        char buf[160];
                        std::snprintf(buf, sizeof(buf),
                                      "Unlocked exclusive vehicle for Pay 'n' Spray (#%d, GUID=0x%llX_%llX)",
                                      n, static_cast<unsigned long long>(veh.High),
                                      static_cast<unsigned long long>(veh.Low));
                        log_line(buf);
                    }
                    g_last_cleaned = veh;
                }
            }
        }
    }
    reinterpret_cast<RawHandler>(static_cast<void*>(g_page->original))(ctx);
}

TrampolinePage* alloc_near(std::uintptr_t target) {
    for (std::uintptr_t off = 0x10000; off < 0x70000000ULL; off += 0x10000) {
        for (int dir = -1; dir <= 1; dir += 2) {
            std::uintptr_t cand = ((dir < 0) ? (target - off) : (target + off)) & ~0xFFFFULL;
            if (cand < 0x10000) continue;
            void* p = VirtualAlloc(reinterpret_cast<void*>(cand), 0x1000,
                                   MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
            if (p) {
                std::intptr_t rel = reinterpret_cast<std::intptr_t>(p) - static_cast<std::intptr_t>(target + 5);
                if (rel >= INT32_MIN && rel <= INT32_MAX) return reinterpret_cast<TrampolinePage*>(p);
                VirtualFree(p, 0, MEM_RELEASE);
            }
        }
    }
    return nullptr;
}

DWORD WINAPI init_thread(LPVOID) {
    init_log_path();

    // Wait up to 60s for game_scarlett_master.exe to be mapped by vodka.exe
    for (int i = 0; i < 120; ++i) {
        g_base = find_game_base();
        if (g_base) break;
        Sleep(500);
    }
    if (!g_base) {
        log_line("ERROR: game_scarlett_master.exe (v1.0.2.1) not found in memory.");
        return 1;
    }

    int nf = resolve_natives();
    if (nf < 5) {
        char b[96]; std::snprintf(b, sizeof(b), "ERROR: only %d/7 natives resolved.", nf);
        log_line(b);
        return 2;
    }

    g_handler = reinterpret_cast<std::uint8_t*>(g_base + kRvaPlayerPedId);
    if (std::memcmp(g_handler, kExpectedPedId, 8) != 0) {
        log_line("NOTICE: PLAYER_PED_ID already hooked or signature mismatch; skipping.");
        return 3;
    }

    g_page = alloc_near(reinterpret_cast<std::uintptr_t>(g_handler));
    if (!g_page) {
        log_line("ERROR: failed to allocate near trampoline.");
        return 4;
    }

    const std::uint8_t ec[8] = {0xFF, 0x25, 0x02, 0x00, 0x00, 0x00, 0xCC, 0xCC};
    std::memcpy(g_page->entry, ec, 8);
    g_page->target = reinterpret_cast<void*>(&detour_ped_id);

    std::memcpy(g_page->original, kExpectedPedId, 7);
    const std::uint8_t jb[6] = {0xFF, 0x25, 0x00, 0x00, 0x00, 0x00};
    std::memcpy(g_page->original + 7, jb, 6);
    std::uint64_t ret = reinterpret_cast<std::uint64_t>(g_handler + 7);
    std::memcpy(g_page->original + 13, &ret, 8);

    std::uint64_t orig8 = 0, hook8 = 0;
    std::memcpy(&orig8, kExpectedPedId, 8);
    std::uint8_t patch[8] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, kExpectedPedId[7]};
    std::int32_t rel = static_cast<std::int32_t>(
        reinterpret_cast<std::intptr_t>(g_page->entry) - reinterpret_cast<std::intptr_t>(g_handler + 5));
    std::memcpy(patch + 1, &rel, 4);
    std::memcpy(&hook8, patch, 8);

    DWORD oldp = 0;
    if (!VirtualProtect(g_handler, 8, PAGE_EXECUTE_READWRITE, &oldp)) {
        log_line("ERROR: VirtualProtect failed.");
        return 5;
    }
    InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(g_handler),
                                 static_cast<LONG64>(hook8), static_cast<LONG64>(orig8));
    FlushInstructionCache(GetCurrentProcess(), g_handler, 8);
    DWORD dummy = 0;
    VirtualProtect(g_handler, 8, oldp, &dummy);

    char okmsg[128];
    std::snprintf(okmsg, sizeof(okmsg), "Pay 'n' Spray Unlocker ACTIVE (%d/7 natives OK, base=0x%llX)",
                  nf, static_cast<unsigned long long>(g_base));
    log_line(okmsg);
    return 0;
}

} // namespace

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        g_module = hinst;
        DisableThreadLibraryCalls(hinst);
        HANDLE th = CreateThread(nullptr, 0, init_thread, nullptr, 0, nullptr);
        if (th) CloseHandle(th);
    }
    return TRUE;
}
