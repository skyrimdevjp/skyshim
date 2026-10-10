#pragma once

namespace Patches::WaterflowAnimation
{
    namespace detail
    {
        inline REL::Relocation<uint32_t*> g_ApplicationRunTime;  // Skyshim: 値は Install() で入れる(DLL の読み込み時に Address Library を読まない。MO2 の仮想フォルダが用意される前に読まれるため。問題 58)

        inline float g_Timer = 8 * 3600;  // Game timer inits to 8 AM

        inline void update_timer()
        {
            g_Timer = g_Timer + RE::GetSecondsSinceLastFrame() * Settings::Patches::fWaterflowSpeed.GetValue();
            if (g_Timer > 86400)  // reset timer to 0 if we go past 24 hours
                g_Timer = g_Timer - 86400;
        }

        void PatchWaterflowAnimation();
    }

    inline void Install()
    {
        detail::g_ApplicationRunTime = decltype(detail::g_ApplicationRunTime){ RELOCATION_ID(523662, 410201) };
        detail::PatchWaterflowAnimation();

        logger::info("installed waterflow animation patch"sv, Settings::Patches::fWaterflowSpeed.GetValue());
    }
}