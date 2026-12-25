// SM3DL US v0.1-beta - reserve-item (flower) centering fix
// for the Wide 800x240 code.ips. BETA, UNTESTED on hardware.
//
// Ported from the proven EU v1.05/v1.10 FixFlower rule:
// patch halfW400 viewport bursts only in command lists that
// also carry a halfW160 bottom-layout burst (any fill).
// Top world list, title list and map-icon list are never
// patched. The stretched pale "ghost" reserve item remains
// a known cosmetic issue, same as EU.
//
// US-specific parts (all derived, none hardware-verified):
// - Title ID 0004000000054000 (CTR-P-AREE).
// - Before hooking, verify the Wide+CaptureScreen code.ips
//   words at the US sites documented in Raihwy3's FINDINGS
//   (core/layout/CaptureScreen). On any mismatch: log and
//   install NO hooks (wrong region/revision protection).
// - Hook addresses are the EU addresses minus 8, matching
//   every documented late EU->US site delta (layout, TR
//   skip, CaptureScreen): gx-enqueue 0x28946C->0x289464,
//   bottom-present 0x1CECEC->0x1CECE4 (the latter equals
//   FINDINGS' copy_bottom 0x1cece4).
// No selector, no census, no live Original, no camera.
// SELECT+START writes counters to the log and stops.
// Credit: Raihwy3 (US proto8/FINDINGS), metroid maniac
// (shared sources/method). Developed by GoJo-San.
#include <3ds.h>
#include <CTRPluginFramework.hpp>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace CTRPluginFramework;

namespace
{
    constexpr u64 kTitleId = 0x0004000000054000ULL;
    constexpr u32 kGxEnqueueFn = 0x00289464u;  // EU 0x28946C - 8
    constexpr u32 kBtmPresentFn = 0x001CECE4u; // EU 0x1CECEC - 8

    File g_log;
    bool g_logOpen = false;
    volatile u32 g_stopping = 0;
    volatile u32 g_inFlight = 0;
    volatile u32 g_frame = 0;
    volatile u32 g_gxTotal = 0;
    volatile u32 g_flowerSeen = 0;
    volatile u32 g_flowerApplied = 0;
    volatile u32 g_flowerSkippedNoBottom = 0;
    volatile u32 g_flowerMaxPerList = 0;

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
        __sync_fetch_and_add(&g_frame, 1u);
        __sync_fetch_and_sub(&g_inFlight, 1u);
        return CallOrig(ctx, r0, r1, r2, r3, sp);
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

    void FixFlower(u32 addr, u32 size)
    {
        if (size < 0x100 || size > 0x10000) return;
        if (!Readable(addr, size)) return;
        volatile u32 *w = reinterpret_cast<volatile u32 *>(addr);
        u32 words = size / 4;
        bool hasBottom160 = false;
        for (u32 i = 0; i + 5 < words; i++)
            if (IsViewportBurst(w, i) &&
                w[i + 3] == 0x00464000u &&
                w[i + 4] == 0x3799999Au)
                hasBottom160 = true;
        if (!hasBottom160)
        {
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
            if (w[i + 3] != 0x00479000u ||
                w[i + 4] != 0x3647AE14u)
                continue;
            __sync_fetch_and_add(&g_flowerSeen, 1u);
            matchedHere++;
            w[i + 3] = 0x00469000u; // Float24(200)
            w[i + 4] = 0x3747AE14u; // stock halfW200 inv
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
        if (ok && (cmd[0] & 0xFFu) == 1)
            FixFlower(cmd[1], cmd[2]);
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
        Logf("[hook] %s %08X -> %s\n", name, fn,
             HookResultName(r));
        return r == HookResult::Success;
    }

} // namespace

namespace CTRPluginFramework
{
    int main()
    {
        const char *logPaths[2] = {
            "sdmc:/sm3dl-us-v0.1-beta.log",
            "/sm3dl-us-v0.1-beta.log"};
        for (const char *path : logPaths)
            if (File::Open(g_log, path,
                           File::WRITE | File::CREATE |
                               File::TRUNCATE) == 0)
            { g_logOpen = true; break; }

        OSD::Notify("SM3DL US v0.1-beta flower fix (UNTESTED)");
        Logf("SM3DL US v0.1-beta reserve-item centering fix, "
             "BETA UNTESTED on hardware. Requires Wide800 "
             "code.ips (core+layout+CaptureScreen, no camera/"
             "exheader). SELECT+START writes counters.\n");
        u64 tid = Process::GetTitleID();
        Logf("[process] title_id %016llX version %u\n",
             (unsigned long long)tid, Process::GetVersion());
        if (tid != kTitleId)
        {
            Logf("Title ID mismatch: nothing done.\n");
            OSD::Notify("SM3DL US: wrong Title ID, no hooks");
            if (g_logOpen) g_log.Close();
            Process::WaitForExit();
            return 0;
        }

        // Verify Wide+CaptureScreen IPS words (US sites,
        // Raihwy3 FINDINGS). Any mismatch: no hooks at all.
        struct Expect { const char *name; u32 va; u32 word; };
        const Expect expect[] = {
            {"core-width-r1", 0x100B98, 0xE3A01E32},
            {"core-framebuffer-800f", 0x1026C0, 0x44480000},
            {"core-mode-wide", 0x102760, 0x00000701},
            {"core-render-target", 0x1C76D4, 0xE3A03E32},
            {"core-tr-skip", 0x1CF49C, 0xEA00000B},
            {"core-render-buffer", 0x28F018, 0xE3A04E32},
            {"core-ctor-width", 0x2DE420, 0xE3A02E32},
            {"core-layout-width", 0x38CFA8, 0xE3A00E32},
            {"cap-top-blit1", 0x333E64, 0xEB01B645},
            {"cap-top-blit2", 0x333FB8, 0xEB01B5F0},
            {"cap-bottom-copy", 0x1D1AF4, 0xEB073F24},
            {"cap-bottom-320f", 0x3340FC, 0x43A00000},
            {"cap-stub-top", 0x3A1780, 0xEDDF0A00},
            {"cap-stub-bottom", 0x3A178C, 0xE2808007},
        };
        bool allOk = true;
        for (const Expect &e : expect)
        {
            u32 got = 0;
            bool ok = ReadWord(e.va, got) && got == e.word;
            if (!ok) allOk = false;
            Logf("[verify] %s %08X expect=%08X got=%08X %s\n",
                 e.name, e.va, e.word, got, ok ? "OK" : "MISMATCH");
        }
        if (!allOk)
        {
            Logf("[verify] FAILED: no hooks installed. "
                 "Check code.ips / region / revision.\n");
            OSD::Notify("SM3DL US: IPS verify FAILED, no hooks");
            if (g_logOpen) { g_log.Flush(); g_log.Close(); }
            Process::WaitForExit();
            return 0;
        }

        Hook btmHook, gxHook;
        bool btmOk = TryHook(btmHook, "BTM-present",
                             kBtmPresentFn,
                             (u32)BtmPresentCallback);
        bool gxOk = TryHook(gxHook, "gx-enqueue",
                            kGxEnqueueFn, (u32)GxCallback);
        Logf("[hook] btm=%d gx=%d\n", btmOk ? 1 : 0,
             gxOk ? 1 : 0);
        if (g_logOpen) g_log.Flush();
        OSD::Notify(gxOk ? "SM3DL US beta: flower fix ON"
                         : "SM3DL US beta: gx hook FAILED");

        while (true)
        {
            svcSleepThread(10 * 1000 * 1000LL);
            Controller::Update();
            if (Controller::IsKeysDown(Select | Start))
                break;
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
        Logf("[flower] frames=%u gxTotal=%u seen=%u "
             "applied=%u maxPerList=%u skippedNoBottom=%u\n",
             g_frame, g_gxTotal, g_flowerSeen,
             g_flowerApplied, g_flowerMaxPerList,
             g_flowerSkippedNoBottom);
        Logf("[done] select-start\n");
        if (g_logOpen) { g_log.Flush(); g_log.Close(); }
        OSD::Notify("SM3DL US beta: log written");
        Process::WaitForExit();
        return 0;
    }
}
