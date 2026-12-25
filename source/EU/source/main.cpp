// SM3DL EU v1.10 - REVERT to proven v1.07 behaviour.
// v1.08 ghost rule (patch any 0x2000-0x6000 list with a
// halfW400 burst) broke the title screen logo (user photo
// 2026-12-23: duplicated/squeezed logo) - the title list
// falls in that size range. v1.09 carried it plus an
// unproven boot selector (code.ips rename). Both removed:
// FixFlower gating is exactly v1.07 (halfW160 bottom list
// only), selector is save-only shell as in v1.07, boot
// stays Wide via code.ips. Ghost remains known cosmetic.
// SM3DL EU v1.10 - selector + CaptureScreen verify +
// bottom reserve-item flower viewport fix (v1.05, proven:
// in-level flower centred in circle, correct shape) +
// map-icon + pause/resume fix: patch halfW400 tail only in lists carrying halfW160 bottom-layout burst (any fill).
// v1.05 log sent was truncated at census arm (15 lines, no
// flower counters); photos prove centred flower, map icon
// small/right in its bubble, and touch/eat animation jumps
// sideways then returns. No map or touch-animation frame has
// ever been captured, so no blind top-list/model patch:
// patching fill=1 could break Wide world rendering.
// v1.10 keeps the v1.05 bottom tail viewport fix exactly
// (halfW 400->200, inv 3747AE14) but patches EVERY matching
// burst in the bottom list instead of returning after the
// first (candidate fix if the eat animation adds a second
// matching burst and the flower tail was left unpatched).
// Census: window0 at t>=15s (stay on world map), window1
// armed by first Touchpad press after window0 (tap the
// reserve flower in a level). Snapshots/inventory/viewport
// bursts are tagged by window; signature matches in other
// fills are counted read-only (map icon candidate), never
// patched. IPS byte-identical to v0.97-v1.05 (Wide+Capture);
// selector/touch untouched. Hooks never disabled, no SD in
// hooks, quiesce before dump.
// Credit: Raihwy3 US proto8/FINDINGS (no licence: private,
// credit, no redistribution); Majora selector ideas only.
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace CTRPluginFramework;

namespace
{
    constexpr u64 kTitleId = 0x0004000000053F00ULL;
    constexpr u32 kSettingsMagic = 0x53334D53; // "SM3S"
    constexpr u32 kModeOriginal = 0;
    constexpr u32 kModeWide = 1;
    const char *kSettingsPaths[2] = {
        "sdmc:/luma/titles/0004000000053F00/sm3dl-selector-a.bin",
        "sdmc:/luma/titles/0004000000053F00/sm3dl-selector-b.bin"};

    File g_log;
    bool g_logOpen = false;

    struct Settings
    {
        u32 magic;
        u32 version;
        u32 mode;
        u32 sequence;
        u32 crc;
        u32 reserved[3];
    };

    void Logf(const char *fmt, ...)
    {
        if (!g_logOpen) return;
        char tmp[1024];
        va_list ap; va_start(ap, fmt);
        int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
        va_end(ap);
        if (n > 0)
        {
            if (n >= (int)sizeof(tmp)) n = sizeof(tmp) - 1;
            g_log.Write(tmp, (u32)n);
        }
    }

    u32 Crc32(const void *data, u32 length)
    {
        const u8 *p = static_cast<const u8 *>(data);
        u32 crc = 0xFFFFFFFF;
        for (u32 i = 0; i < length; i++)
        {
            crc ^= p[i];
            for (int bit = 0; bit < 8; bit++)
                crc = (crc >> 1) ^ (0xEDB88320 & (0 - (crc & 1)));
        }
        return ~crc;
    }

    const char *ModeName(u32 mode)
    {
        return mode == kModeWide ? "Wide 800x240" : "Original";
    }

    bool ReadSettingsSlot(int slot, Settings &out)
    {
        File file;
        if (File::Open(file, kSettingsPaths[slot], File::READ) != 0)
            return false;
        std::memset(&out, 0, sizeof(out));
        int result = file.Read(&out, sizeof(out));
        file.Close();
        bool valid = result == 0 &&
                     out.magic == kSettingsMagic &&
                     out.version == 1 &&
                     out.mode <= kModeWide &&
                     out.crc == Crc32(&out, 16);
        Logf("[settings] slot=%d read=%d valid=%u mode=%u seq=%u\n",
             slot, result, valid ? 1 : 0, out.mode, out.sequence);
        return valid;
    }

    bool SaveSettings(u32 mode, u32 sequence, int slot)
    {
        Settings settings{};
        settings.magic = kSettingsMagic;
        settings.version = 1;
        settings.mode = mode;
        settings.sequence = sequence;
        settings.crc = Crc32(&settings, 16);

        File file;
        int openResult = File::Open(
            file, kSettingsPaths[slot],
            File::WRITE | File::CREATE | File::TRUNCATE | File::SYNC);
        if (openResult != 0)
        {
            Logf("[settings] save slot=%d open=%d FAILED\n",
                 slot, openResult);
            return false;
        }
        int writeResult = file.Write(&settings, sizeof(settings));
        int flushResult = file.Flush();
        file.Close();

        Settings check{};
        bool verified = writeResult == 0 && flushResult == 0 &&
                        ReadSettingsSlot(slot, check) &&
                        check.mode == mode &&
                        check.sequence == sequence;
        Logf("[settings] save slot=%d mode=%u seq=%u write=%d "
             "flush=%d verified=%u\n",
             slot, mode, sequence, writeResult, flushResult,
             verified ? 1 : 0);
        if (g_logOpen) g_log.Flush();
        return verified;
    }

    bool Readable(u32 addr, u32 size)
    {
        if (!size || addr + size < addr) return false;
        MemInfo info{}; PageInfo page{};
        if (R_FAILED(svcQueryMemory(&info, &page, addr)))
            return false;
        if (info.state == MEMSTATE_FREE ||
            info.state == MEMSTATE_RESERVED ||
            info.state == MEMSTATE_IO ||
            !(info.perm & MEMPERM_READ))
            return false;
        return addr >= info.base_addr &&
               addr + size <= info.base_addr + info.size;
    }

    bool ReadWord(u32 va, u32 &out)
    {
        if (!Readable(va, 4)) return false;
        out = *reinterpret_cast<const volatile u32 *>(va);
        return true;
    }




    // ---- v1.02 GX command-list census ----
    constexpr u32 kGxEnqueueFn = 0x0028946Cu;
    constexpr u32 kBtmPresentFn = 0x001CECECu;
    volatile u32 g_stopping = 0;
    volatile u32 g_inFlight = 0;
    volatile u32 g_frame = 0;
    volatile u32 g_fillInFrame = 0;
    volatile u32 g_gxTotal = 0;
    volatile u32 g_armFrame = 0xFFFFFFFFu;
    volatile u32 g_window = 0; // 0=map, 1=touch
    volatile u32 g_mapDone = 0;
    u32 g_startTickMs = 0;
    u32 TickMs() { return (u32)(svcGetSystemTick() / 268112ULL); }
    u32 ElapsedMs() { return TickMs() - g_startTickMs; }

    struct Snap { u32 addr; u32 size; u32 fill; u32 frame; u32 window; volatile u32 done; u32 buf[0x4000]; };
    Snap g_snaps[16] = {};
    struct Inv { u32 frame; u32 fill; u32 id; u32 addr; u32 size; u32 window; };
    Inv g_inv[1024] = {};
    volatile u32 g_invCount = 0;
    // Viewport-burst inventory during capture windows only.
    struct Burst { u32 frame; u32 fill; u32 size; u32 off; u32 halfW; u32 window; };
    Burst g_bursts[256] = {};
    volatile u32 g_burstCount = 0;
    volatile u32 g_sigByFill[8] = {};
    volatile u32 g_flowerMaxPerList = 0;

    bool CaptureActive()
    {
        return g_armFrame != 0xFFFFFFFFu &&
               g_frame >= g_armFrame &&
               g_frame < g_armFrame + 8;
    }
    void TakeSnap(u32 addr, u32 size, u32 fill)
    {
        if (!size || size > sizeof(g_snaps[0].buf)) return;
        for (int i = 0; i < 16; i++)
            if (g_snaps[i].done && g_snaps[i].window == g_window &&
                g_snaps[i].fill == fill &&
                g_snaps[i].size == size)
                return;
        for (int i = 0; i < 16; i++)
        {
            if (g_snaps[i].done) continue;
            if (!Readable(addr, size)) return;
            std::memcpy(g_snaps[i].buf,
                        reinterpret_cast<const void *>(addr), size);
            g_snaps[i].addr = addr; g_snaps[i].size = size;
            g_snaps[i].fill = fill; g_snaps[i].frame = g_frame;
            g_snaps[i].window = g_window;
            __sync_synchronize();
            g_snaps[i].done = 1;
            return;
        }
    }
    int HookEnter()
    {
        __sync_fetch_and_add(&g_inFlight, 1u);
        if (g_stopping)
        {
            __sync_fetch_and_sub(&g_inFlight, 1u);
            return 0;
        }
        return 1;
    }
    bool ReadStackWords(u32 sp, u32 *out, u32 words)
    {
        if (!sp || (sp & 3u) ||
            (sp & 0xFFFF0000u) != 0x0FFF0000u)
            return false;
        if ((u64)sp + words * 4u > 0x10000000u) return false;
        if (!Readable(sp, words * 4)) return false;
        for (u32 i = 0; i < words; i++)
            out[i] = *reinterpret_cast<const volatile u32 *>(sp + i * 4);
        return true;
    }
    u32 CallOrig(HookContext &ctx, u32 r0, u32 r1, u32 r2,
                 u32 r3, u32 sp)
    {
        u32 a[8] = {};
        ReadStackWords(sp, a, 8);
        return ctx.OriginalFunction<u32>(
            r0, r1, r2, r3, a[0], a[1], a[2], a[3],
            a[4], a[5], a[6], a[7]);
    }
    __attribute__((used)) u32 BtmPresentImpl(
        u32 r0, u32 r1, u32 r2, u32 r3, u32 lr, u32 sp)
    {
        HookContext &ctx = HookContext::GetCurrent();
        if (!HookEnter()) return CallOrig(ctx, r0, r1, r2, r3, sp);
        g_fillInFrame = 0;
        __sync_fetch_and_add(&g_frame, 1u);
        __sync_fetch_and_sub(&g_inFlight, 1u);
        return CallOrig(ctx, r0, r1, r2, r3, sp);
    }

    // v1.05 flower viewport fix (proven centred) + v1.10:
    // patch every matching burst in the bottom list; count
    // the same signature read-only in other fills (map icon
    // candidate) during capture windows; inventory viewport
    // bursts (halfW 160/200/400) during capture windows.
    volatile u32 g_flowerApplied = 0;
    volatile u32 g_flowerSeen = 0;
    volatile u32 g_flowerHalfW = 200; // stock top half-width
    u32 Float24(u32 v) // v = mantissa*2^e, 1<=m<2
    {
        u32 e = 0;
        while ((1u << (e + 1)) <= v) e++;
        u32 mant = (v << 16) >> e; // 1.xxxx in 17 bits
        return ((63 + e) << 16) | (mant & 0xFFFFu);
    }
    bool IsViewportBurst(const volatile u32 *w, u32 i)
    {
        u32 hdr = w[i + 1];
        return w[i] == 0x0045E000u &&
               (hdr & 0xFFFFu) == 0x041u &&
               ((hdr >> 20) & 0x7FFu) == 3u &&
               (hdr >> 31) != 0 &&
               w[i + 2] == 0x38111112u;
    }
    volatile u32 g_flowerSkippedNoBottom = 0;
    void FixFlower(u32 addr, u32 size)
    {
        if (size < 0x100 || size > 0x10000) return;
        bool capture = CaptureActive();
        if (!Readable(addr, size)) return;
        volatile u32 *w = reinterpret_cast<volatile u32 *>(addr);
        u32 words = size / 4;
        // v1.10: fill index is NOT reliable. Map log: fill2 =
        // top reserve-item list (1CB0, single halfW400 burst,
        // no halfW160) and patching it shrank the map icon;
        // bottom was fill3. In level bottom is fill2 with
        // halfW160 layout bursts + halfW400 flower tail.
        // Pause likely shifts fills again (flower biased
        // after resume). Rule: patch halfW400 bursts only
        // in a list that also carries a halfW160 burst
        // (bottom layout signature), any fill. Top world
        // list (27B0, halfW400 only) never patched.
        bool hasBottom160 = false;
        for (u32 i = 0; i + 5 < words; i++)
            if (IsViewportBurst(w, i) &&
                w[i + 3] == 0x00464000u &&
                w[i + 4] == 0x3799999Au)
                hasBottom160 = true;
        bool bottom = hasBottom160;
        if (!bottom && !capture)
        {
            // count would-be matches skipped (map icon)
            for (u32 i = 0; i + 5 < words; i++)
                if (IsViewportBurst(w, i) &&
                    w[i + 3] == 0x00479000u &&
                    w[i + 4] == 0x3647AE14u)
                    __sync_fetch_and_add(
                        &g_flowerSkippedNoBottom, 1u);
            return;
        }
        u32 matchedHere = 0;
        for (u32 i = 0; i + 5 < words; i++)
        {
            if (!IsViewportBurst(w, i)) continue;
            if (capture && g_burstCount < 256)
            {
                u32 n = __sync_fetch_and_add(&g_burstCount, 1u);
                if (n < 256)
                {
                    g_bursts[n].frame = g_frame;
                    g_bursts[n].fill = g_fillInFrame;
                    g_bursts[n].size = size;
                    g_bursts[n].off = i * 4;
                    g_bursts[n].halfW = w[i + 3];
                    g_bursts[n].window = g_window;
                }
            }
            if (w[i + 3] != 0x00479000u ||
                w[i + 4] != 0x3647AE14u)
                continue;
            if (!bottom)
            {
                if (capture && g_fillInFrame < 8)
                    __sync_fetch_and_add(
                        &g_sigByFill[g_fillInFrame], 1u);
                continue;
            }
            __sync_fetch_and_add(&g_flowerSeen, 1u);
            matchedHere++;
            u32 hw = g_flowerHalfW;
            w[i + 3] = Float24(hw);
            // inv ~ 1/halfW^2: exact stock pair halfW200 ->
            // 044=3747AE14 (v1.05 proven centred flower).
            float ratio = 200.0f / (float)hw;
            float inv = 1.1901855032192543e-05f * ratio * ratio;
            u32 bits; std::memcpy(&bits, &inv, 4);
            w[i + 4] = bits;
            __sync_synchronize();
            __sync_fetch_and_add(&g_flowerApplied, 1u);
        }
        if (matchedHere > g_flowerMaxPerList)
            g_flowerMaxPerList = matchedHere;
    }
    __attribute__((used)) u32 GxImpl(
        u32 r0, u32 r1, u32 r2, u32 r3, u32 lr, u32 sp)
    {
        HookContext &ctx = HookContext::GetCurrent();
        if (!HookEnter()) return CallOrig(ctx, r0, r1, r2, r3, sp);
        __sync_fetch_and_add(&g_gxTotal, 1u);
        u32 cmd[8] = {};
        bool ok = r1 && !(r1 & 3u) && Readable(r1, 32);
        if (ok)
            for (int i = 0; i < 8; i++)
                cmd[i] = *reinterpret_cast<const volatile u32 *>(r1 + i * 4);
        if (ok)
        {
            u32 id = cmd[0] & 0xFFu;
            if (id == 2) // memory fill: new pass
                __sync_fetch_and_add(&g_fillInFrame, 1u);
            if (id == 1)
                FixFlower(cmd[1], cmd[2]);
            if (CaptureActive() && g_invCount < 1024)
            {
                u32 n = __sync_fetch_and_add(&g_invCount, 1u);
                if (n < 1024)
                {
                    g_inv[n].frame = g_frame;
                    g_inv[n].fill = g_fillInFrame;
                    g_inv[n].id = id;
                    g_inv[n].addr = cmd[1];
                    g_inv[n].size = cmd[2];
                    g_inv[n].window = g_window;
                }
                if (id == 1)
                    TakeSnap(cmd[1], cmd[2], g_fillInFrame);
            }
        }
        __sync_fetch_and_sub(&g_inFlight, 1u);
        return CallOrig(ctx, r0, r1, r2, r3, sp);
    }
#define CALLBACK(NAME, IMPL)                                       \
    __attribute__((naked)) u32 NAME(u32, u32, u32, u32)            \
    {                                                              \
        asm volatile(                                              \
            "sub sp, sp, #16\n" "str lr, [sp, #12]\n"              \
            "str lr, [sp, #0]\n" "add r12, sp, #16\n"              \
            "str r12, [sp, #4]\n"                                  \
            "bl _ZN12_GLOBAL__N_1L" IMPL "Emmmmmm\n"                \
            "ldr lr, [sp, #12]\n" "add sp, sp, #16\n" "bx lr\n");  \
    }
    CALLBACK(BtmPresentCallback, "14BtmPresentImpl")
    CALLBACK(GxCallback, "6GxImpl")
#undef CALLBACK

    const char *HookResultName(HookResult r)
    {
        switch (r)
        {
            case HookResult::Success: return "Success";
            case HookResult::InvalidContext:
                return "InvalidContext";
            case HookResult::InvalidAddress:
                return "InvalidAddress";
            case HookResult::AddressAlreadyHooked:
                return "AddressAlreadyHooked";
            case HookResult::TooManyHooks: return "TooManyHooks";
            case HookResult::HookParamsError:
                return "HookParamsError";
            case HookResult::TargetInstructionCannotBeHandledAutomatically:
                return "TargetInstructionCannotBeHandledAutomatically";
            default: return "Unknown";
        }
    }
    bool TryHook(Hook &hook, const char *name, u32 fn, u32 cb)
    {
        hook.InitializeForMitm(fn, cb);
        HookResult r = hook.Enable();
        Logf("[hook] %s fn=%08X result=%s\n", name, fn,
             HookResultName(r));
        return r == HookResult::Success;
    }

    float AsFloat(u32 w)
    {
        float f; std::memcpy(&f, &w, 4); return f;
    }
    // Main-thread decode of one snapshot (PICA200 cmds:
    // value, header{reg, mask, extra, inc}).
    void DecodeSnap(int idx)
    {
        Snap &s = g_snaps[idx];
        if (!s.done) return;
        Logf("[snap] %d win=%u fill=%u frame=%u addr=%08X size=%X\n",
             idx, s.window, s.fill, s.frame, s.addr, s.size);
        u32 words = s.size / 4;
        u32 uniIdx = 0xFFFFFFFFu;
        int uniLines = 0, draws = 0;
        for (u32 off = 0; off + 2 <= words; )
        {
            u32 val = s.buf[off];
            u32 hdr = s.buf[off + 1];
            u32 reg = hdr & 0xFFFFu;
            u32 extra = (hdr >> 20) & 0x7FFu;
            bool inc = (hdr >> 31) != 0;
            if (reg >= 0x300 || extra > 1024 ||
                off + 2 + extra > words)
            {
                Logf("[decode] stop off=%X val=%08X hdr=%08X\n",
                     off * 4, val, hdr);
                break;
            }
            for (u32 k = 0; k <= extra; k++)
            {
                u32 r = inc ? reg + k : reg;
                u32 v = k == 0 ? val : s.buf[off + 1 + k];
                if (r == 0x2C0) uniIdx = v;
                else if (r == 0x2C1 && uniLines < 900 &&
                         (uniIdx == 0x80000020u ||
                          uniIdx == 0x80000040u ||
                          uniIdx == 0x80000056u ||
                          uniIdx == 0x8000005Au))
                {
                    uniLines++;
                    Logf("[uni] snap=%d idx=%08X %08X %g\n",
                         idx, uniIdx, v, (double)AsFloat(v));
                }
                else if ((r >= 0x040 && r <= 0x04D) ||
                         (r >= 0x1E0 && r <= 0x1FF) ||
                         r == 0x22E || r == 0x22F ||
                         (r >= 0x200 && r <= 0x21F))
                {
                    if (r == 0x22E || r == 0x22F) draws++;
                    Logf("[reg] snap=%d off=%X reg=%03X val=%08X\n",
                         idx, off * 4, r, v);
                }
            }
            off += (2 + extra + 1u) & ~1u;
        }
        Logf("[snap-end] %d uniLines=%d draws=%d\n",
             idx, uniLines, draws);
    }
    void DumpCensus()
    {
        Logf("[census] frame=%u gxTotal=%u armFrame=%u inv=%u\n",
             g_frame, g_gxTotal, g_armFrame, g_invCount);
        u32 n = g_invCount < 1024 ? g_invCount : 1024;
        for (u32 i = 0; i < n; i++)
            Logf("[inv] win=%u frame=%u fill=%u id=%u addr=%08X size=%X\n",
                 g_inv[i].window, g_inv[i].frame, g_inv[i].fill,
                 g_inv[i].id, g_inv[i].addr, g_inv[i].size);
        u32 bn = g_burstCount < 256 ? g_burstCount : 256;
        for (u32 i = 0; i < bn; i++)
            Logf("[burst] win=%u frame=%u fill=%u size=%X off=%X halfW=%08X\n",
                 g_bursts[i].window, g_bursts[i].frame,
                 g_bursts[i].fill, g_bursts[i].size,
                 g_bursts[i].off, g_bursts[i].halfW);
        for (int i = 0; i < 16; i++) DecodeSnap(i);
        Logf("[flower] seen=%u applied=%u halfW=%lu maxPerList=%u skippedNoBottom160=%u\n",
             g_flowerSeen, g_flowerApplied,
             (unsigned long)g_flowerHalfW, g_flowerMaxPerList,
             g_flowerSkippedNoBottom);
        Logf("[sig-by-fill] f0=%u f1=%u f2=%u f3=%u f4=%u\n",
             g_sigByFill[0], g_sigByFill[1], g_sigByFill[2],
             g_sigByFill[3], g_sigByFill[4]);
        Logf("[census] done\n");
    }

} // namespace

namespace CTRPluginFramework
{
    int main()
    {
        const char *logPaths[2] = {
            "sdmc:/sm3dl-eu-v1.10.log",
            "/sm3dl-eu-v1.10.log"};
        for (const char *path : logPaths)
            if (File::Open(g_log, path,
                           File::WRITE | File::CREATE |
                               File::TRUNCATE) == 0)
            { g_logOpen = true; break; }

        OSD::Notify("SM3DL EU v1.10 map+pause flower fix");
        Logf("SM3DL EU v1.10 selector + CaptureScreen verify + "
             "v1.05 bottom flower viewport fix gated on halfW160 "
             "bottom-layout burst + map/touch census. Window0 t>=15s: stay "
             "on world map. Window1: first touch after that "
             "(tap reserve flower in level). No top-list patch. "
             "code.ips byte-identical to v0.97-v1.05.\n");
        u64 tid = Process::GetTitleID();
        Logf("[process] title_id %016llX version %u tick %llu\n",
             (unsigned long long)tid, Process::GetVersion(),
             (unsigned long long)svcGetSystemTick());
        if (tid != kTitleId)
        {
            Logf("Title ID mismatch: nothing done.\n");
            if (g_logOpen) g_log.Close();
            Process::WaitForExit();
            return 0;
        }

        // Selector settings: choose newest valid CRC slot.
        Settings slots[2]{};
        bool valid[2] = {ReadSettingsSlot(0, slots[0]),
                         ReadSettingsSlot(1, slots[1])};
        u32 savedMode = kModeWide;
        u32 savedSequence = 0;
        int savedSlot = -1;
        for (int i = 0; i < 2; i++)
        {
            if (!valid[i]) continue;
            if (savedSlot < 0 ||
                (s32)(slots[i].sequence - savedSequence) > 0)
            {
                savedMode = slots[i].mode;
                savedSequence = slots[i].sequence;
                savedSlot = i;
            }
        }
        Logf("[selector] saved mode=%s seq=%u slot=%d\n",
             ModeName(savedMode), savedSequence, savedSlot);

        // Verify v1.02 CaptureScreen EU patch words (read-only).
        // EU sites proven +8 from US by the v0.96 census log.
        struct Expect { const char *name; u32 va; u32 word; };
        const Expect expect[] = {
            {"cap-top-blit1", 0x333E6C, 0xEB01B647},
            {"cap-top-blit2", 0x333FC0, 0xEB01B5F2},
            {"cap-bottom-copy", 0x1D1AFC, 0xEB073F26},
            {"cap-bottom-320f", 0x334104, 0x43A00000},
            {"cap-stub-top", 0x3A1790, 0xEDDF0A00},
            {"cap-stub-bottom", 0x3A179C, 0xE2800807},
            {"core-tr-skip", 0x1CF4A4, 0xEA00000B},
            {"core-layout-width", 0x38CFB0, 0xE3A00E32},
        };
        for (const Expect &e : expect)
        {
            u32 got = 0;
            bool ok = ReadWord(e.va, got) && got == e.word;
            Logf("[verify] %s %08X expect=%08X got=%08X %s\n",
                 e.name, e.va, e.word, got, ok ? "OK" : "MISMATCH");
        }
        g_startTickMs = TickMs();
        Hook btmHook, gxHook;
        TryHook(btmHook, "BTM-present", kBtmPresentFn,
                (u32)BtmPresentCallback);
        TryHook(gxHook, "gx-enqueue", kGxEnqueueFn,
                (u32)GxCallback);
        if (g_logOpen) g_log.Flush();
        OSD::Notify("v1.10: stay on MAP at 15s");

        char message[64];
        std::snprintf(message, sizeof(message),
                      "Display saved: %s - R+SELECT", ModeName(savedMode));
        OSD::Notify(message);

        bool selectorOpen = false;
        bool armNotified = false, doneNotified = false;
        u32 stagedMode = savedMode;
        while (true)
        {
            svcSleepThread(10 * 1000 * 1000LL);
            Controller::Update();

            if (!g_mapDone && g_armFrame == 0xFFFFFFFFu &&
                ElapsedMs() >= 15000)
            {
                g_window = 0;
                g_armFrame = g_frame + 1;
                armNotified = true;
                Logf("[census] map armed frame=%u elapsed=%u\n",
                     g_armFrame, ElapsedMs());
                OSD::Notify("v1.10 MAP capture...");
                if (g_logOpen) g_log.Flush();
            }
            if (armNotified && !g_mapDone &&
                g_frame >= g_armFrame + 10)
            {
                g_mapDone = 1;
                g_armFrame = 0xFFFFFFFFu;
                armNotified = false;
                Logf("[census] map done frame=%u\n", g_frame);
                OSD::Notify("v1.10 map done: level, tap flower");
                if (g_logOpen) g_log.Flush();
            }
            if (g_mapDone && !doneNotified &&
                g_armFrame == 0xFFFFFFFFu &&
                Controller::IsKeyPressed(Touchpad))
            {
                g_window = 1;
                g_armFrame = g_frame + 1;
                armNotified = true;
                Logf("[census] touch armed frame=%u elapsed=%u\n",
                     g_armFrame, ElapsedMs());
                OSD::Notify("v1.10 TOUCH capture...");
                if (g_logOpen) g_log.Flush();
            }
            if (g_mapDone && armNotified && !doneNotified &&
                g_frame >= g_armFrame + 10)
            {
                doneNotified = true;
                OSD::Notify("v1.10 census DONE - SELECT+START");
            }
            if (Controller::IsKeysDown(Select | Start))
                break;

            if (Controller::IsKeysPressed(R | Select))
            {
                selectorOpen = !selectorOpen;
                stagedMode = savedMode;
                Logf("[selector] open=%u staged=%s\n",
                     selectorOpen ? 1 : 0, ModeName(stagedMode));
                if (selectorOpen)
                {
                    std::snprintf(message, sizeof(message),
                                  "Display: %s  R+Left/Right R+A",
                                  ModeName(stagedMode));
                    OSD::Notify(message);
                }
                else
                    OSD::Notify("Display selector closed");
                if (g_logOpen) g_log.Flush();
                continue;
            }

            // Live flower trim (main thread; hook reads hw)
            if (Controller::IsKeyDown(L) &&
                (Controller::IsKeyPressed(DPadUp) ||
                 Controller::IsKeyPressed(DPadDown)))
            {
                u32 hw = g_flowerHalfW;
                if (Controller::IsKeyPressed(DPadUp) && hw < 240)
                    hw += 10;
                if (Controller::IsKeyPressed(DPadDown) && hw > 160)
                    hw -= 10;
                g_flowerHalfW = hw;
                char msg[64];
                std::snprintf(msg, sizeof(msg),
                              "Flower halfW=%lu", (unsigned long)hw);
                OSD::Notify(msg);
                Logf("[flower-trim] halfW=%lu\n", (unsigned long)hw);
                if (g_logOpen) g_log.Flush();
                continue;
            }

            if (!selectorOpen) continue;

            if (Controller::IsKeyDown(R) &&
                Controller::IsKeyPressed(DPadLeft))
            {
                stagedMode = kModeOriginal;
                Logf("[selector] staged=Original\n");
                OSD::Notify("Display: Original  R+A save");
            }
            else if (Controller::IsKeyDown(R) &&
                     Controller::IsKeyPressed(DPadRight))
            {
                stagedMode = kModeWide;
                Logf("[selector] staged=Wide 800x240\n");
                OSD::Notify("Display: Wide 800x240  R+A save");
            }
            else if (Controller::IsKeyDown(R) &&
                     Controller::IsKeyPressed(A))
            {
                int nextSlot = savedSlot == 0 ? 1 : 0;
                u32 nextSequence = savedSequence + 1;
                if (SaveSettings(stagedMode, nextSequence, nextSlot))
                {
                    savedMode = stagedMode;
                    savedSequence = nextSequence;
                    savedSlot = nextSlot;
                    selectorOpen = false;
                    std::snprintf(message, sizeof(message),
                                  "Saved %s for next stage",
                                  ModeName(savedMode));
                    OSD::Notify(message);
                    Logf("[selector] saved=%s seq=%u slot=%d\n",
                         ModeName(savedMode), savedSequence, savedSlot);
                }
                else
                {
                    OSD::Notify("Display save FAILED - see log");
                    Logf("[selector] save failed, staged kept\n");
                }
                if (g_logOpen) g_log.Flush();
            }
            else if (Controller::IsKeyPressed(B))
            {
                selectorOpen = false;
                stagedMode = savedMode;
                Logf("[selector] cancelled, saved=%s\n",
                     ModeName(savedMode));
                OSD::Notify("Display selector cancelled");
                if (g_logOpen) g_log.Flush();
            }
        }

        g_stopping = 1;
        __sync_synchronize();
        u32 waitMs = 0;
        while (g_inFlight && waitMs < 2000)
        {
            svcSleepThread(10 * 1000 * 1000LL);
            waitMs += 10;
        }
        Logf("[quiesce] inFlight=%u waitMs=%u\n",
             g_inFlight, waitMs);
        DumpCensus();
        Logf("[done] select-start saved=%s seq=%u slot=%d\n",
             ModeName(savedMode), savedSequence, savedSlot);
        if (g_logOpen) { g_log.Flush(); g_log.Close(); }
        OSD::Notify("SM3DL EU v1.10: log written");
        Process::WaitForExit();
        return 0;
    }
}
