#pragma once

namespace Fixes::InitializeHitDataNullPtrCrash
{
    namespace detail
    {
        struct Patch final : Xbyak::CodeGenerator
        {
            explicit Patch(uintptr_t a_target)
            {
                Xbyak::Label out;
                // At the point where this is injected we're still moving function parameters into the correct registers.
                // The function uses weapon as rdi, but it's passed to the function in r9.
                // So we clear rdi and only move r9 there if it's safe to do so.
#ifdef SKYRIM_AE
                xor_(rdi, rdi);
#else
                xor_(r15, r15);
#endif
                test(r9, r9);
                jz(out);
                mov(rbx, qword[r9]);  // rbx is free to clobber at this point
                test(rbx, rbx);
#ifdef SKYRIM_AE
                cmovnz(rdi, r9);  // keep weapon only if weapon->object != NULL
#else
                cmovnz(r15, r9);
#endif
                L(out);
                mov(rbp, r8);  // Restore this from where the trampoline jump was placed
                jmp(ptr[rip]);
                dq(a_target + 0x6);
            }
        };
    }

    inline void Install()
    {
        // Skyshim: SE 側の ID は 42832 が正しい(元は RELOCATION_ID(44001, 44001)。1.5.97 の ID 44001 は別の関数で、+0xE は関数の先頭の
        // 命令の途中。書き換えると、そこから戻った先が命令の途中になり落ちる。2026-10-06 のレビューで見つかった。docs/PROBLEMS.md の問題 48)。
        REL::Relocation target{ RELOCATION_ID(42832, 44001), VAR_NUM(0xE, 0x10) };

        // 置き換える 6 バイト(mov r15/rdi, r9; mov rbp, r8)を確かめてから書く。違えば入れない。
        constexpr std::uint8_t expected[] = { VAR_NUM(0x4D, 0x49), 0x8B, 0xF9, 0x49, 0x8B, 0xE8 };
        if (std::memcmp(reinterpret_cast<const void*>(target.address()), expected, sizeof(expected)) != 0) {
            logger::error("initialize hit data nullptr crash fix NOT installed: unexpected instructions at the patch site"sv);
            return;
        }

        detail::Patch p(target.address());
        p.ready();

        auto& trampoline = SKSE::GetTrampoline();
        target.write_branch<6>(trampoline.allocate(p));

        logger::info("installed initialize hit data nullptr crash"sv);
    }
}