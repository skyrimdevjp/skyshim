#pragma once
// 設定。キーの名前と既定値は、SSE Engine Fixes 7.0.20 の src/settings.h と同じ(同じ EngineFixes.toml をそのまま読める)。
// 元は REX::TOML(powerof3 版の CommonLibSSE)で読む。Skyshim の CommonLibSSE-NG には無いので、settings.cpp の自前の読み取りを使う。

#include <cstdint>

namespace Settings
{
    namespace detail
    {
        enum class Type { kBool, kI32, kU32, kF32 };

        // 設定の 1 項目を、読み取りの対象として登録する。
        void Register(const char* a_section, const char* a_key, Type a_type, void* a_value);
    }

    template <class T, detail::Type TYPE>
    class Setting
    {
    public:
        Setting(const char* a_section, const char* a_key, T a_default) :
            _value(a_default)
        {
            detail::Register(a_section, a_key, TYPE, &_value);
        }

        [[nodiscard]] T GetValue() const { return _value; }

        // Skyshim: 設定ファイルの値にかかわらず、実行環境の側で止めるときに使う(1.7.104 で未確認の修正)。
        void SetValue(T a_value) { _value = a_value; }

    private:
        T _value;
    };

    using Bool = Setting<bool, detail::Type::kBool>;
    using I32 = Setting<std::int32_t, detail::Type::kI32>;
    using U32 = Setting<std::uint32_t, detail::Type::kU32>;
    using F32 = Setting<float, detail::Type::kF32>;

    namespace General
    {
        inline Bool bVerboseLogging("General", "bVerboseLogging", false);
        inline Bool bCleanSKSECoSaves("General", "bCleanSKSECoSaves", false);
    }

    namespace Fixes
    {
        inline Bool bArcheryDownwardAiming("Fixes", "bArcheryDownwardAiming", true);
        inline Bool bAnimationLoadSignedCrash("Fixes", "bAnimationLoadSignedCrash", true);
        inline Bool bBethesdaNetCrash("Fixes", "bBethesdaNetCrash", true);
        inline Bool bBGSKeywordFormLoadCrash("Fixes", "bBGSKeywordFormLoadCrash", true);
        inline Bool bBSLightingAmbientSpecular("Fixes", "bBSLightingAmbientSpecular", true);
        inline Bool bBSLightingShaderForceAlphaTest("Fixes", "bBSLightingShaderForceAlphaTest", true);
        inline Bool bBSLightingShaderParallaxBug("Fixes", "bBSLightingShaderParallaxBug", true);
        inline Bool bBSLightingShaderPropertyShadowMap("Fixes", "bBSLightingShaderPropertyShadowMap", true);
        inline Bool bBSTempEffectNiRTTI("Fixes", "bBSTempEffectNiRTTI", true);
        inline Bool bCalendarSkipping("Fixes", "bCalendarSkipping", true);
        inline Bool bCellInit("Fixes", "bCellInit", true);
        inline Bool bClimateLoad("Fixes", "bClimateLoad", true);
        inline Bool bConjurationEnchantAbsorbs("Fixes", "bConjurationEnchantAbsorbs", true);
        inline Bool bCreateArmorNodeNullPtrCrash("Fixes", "bCreateArmorNodeNullPtrCrash", true);
        inline Bool bDoublePerkApply("Fixes", "bDoublePerkApply", true);
        inline Bool bEquipShoutEventSpam("Fixes", "bEquipShoutEventSpam", true);
        inline Bool bESLCELLLoadBug("Fixes", "bESLCELLLoadBug", true);
        inline Bool bFaceGenMorphDataHeadNullPtrCrash("Fixes", "bFaceGenMorphDataHeadNullPtrCrash", true);
        inline Bool bGetKeywordItemCount("Fixes", "bGetKeywordItemCount", true);
        inline Bool bGHeapLeakDetectionCrash("Fixes", "bGHeapLeakDetectionCrash", true);
        inline Bool bGlobalTime("Fixes", "bGlobalTime", true);
        inline Bool bInitializeHitDataNullPtrCrash("Fixes", "bInitializeHitDataNullPtrCrash", true);
        inline Bool bLipSync("Fixes", "bLipSync", true);
        inline Bool bMemoryAccessErrors("Fixes", "bMemoryAccessErrors", true);
        inline Bool bMO5STypo("Fixes", "bMO5STypo", true);
        inline Bool bMusicOverlap("Fixes", "bMusicOverlap", true);
        inline Bool bNiControllerNoTarget("Fixes", "bNiControllerNoTarget", true);
        inline Bool bNullProcessCrash("Fixes", "bNullProcessCrash", true);
        inline Bool bPerkFragmentIsRunning("Fixes", "bPerkFragmentIsRunning", true);
        inline Bool bPrecomputedPaths("Fixes", "bPrecomputedPaths", true);
        inline Bool bRemovedSpellBook("Fixes", "bRemovedSpellBook", true);
        inline Bool bSaveScreenshots("Fixes", "bSaveScreenshots", true);
        inline Bool bSavedHavokDataLoadInit("Fixes", "bSavedHavokDataLoadInit", true);
        inline Bool bShadowSceneNodeNullPtrCrash("Fixes", "bShadowSceneNodeNullPtrCrash", true);
        inline Bool bTextureLoadCrash("Fixes", "bTextureLoadCrash", true);
        inline Bool bTorchLandscape("Fixes", "bTorchLandscape", true);
        inline Bool bTreeReflections("Fixes", "bTreeReflections", true);
        inline Bool bVerticalLookSensitivity("Fixes", "bVerticalLookSensitivity", true);
        inline Bool bWeaponBlockScaling("Fixes", "bWeaponBlockScaling", true);
    }

    namespace Patches
    {
        inline Bool bDisableChargenPrecache("Patches", "bDisableChargenPrecache", false);
        inline Bool bDisableSnowFlag("Patches", "bDisableSnowFlag", false);
        inline Bool bEnableAchievementsWithMods("Patches", "bEnableAchievementsWithMods", true);
        inline Bool bFormCaching("Patches", "bFormCaching", true);
        inline Bool bINISettingCollection("Patches", "bINISettingCollection", true);
        inline Bool bMaxStdIO("Patches", "bMaxStdIO", true);
        inline Bool bRegularQuicksaves("Patches", "bRegularQuicksaves", false);
        inline Bool bSafeExit("Patches", "bSafeExit", true);
        inline Bool bSaveAddedSoundCategories("Patches", "bSaveAddedSoundCategories", true);
        inline I32  iSaveGameMaxSize("Patches", "iSaveGameMaxSize", 128);
        inline Bool bScrollingDoesntSwitchPOV("Patches", "bScrollingDoesntSwitchPOV", false);
        inline F32  fSleepWaitTimeModifier("Patches", "fSleepWaitTimeModifier", 1.0f);
        inline Bool bTreeLodReferenceCaching("Patches", "bTreeLodReferenceCaching", true);
        inline Bool bWaterflowAnimation("Patches", "bWaterflowAnimation", true);
        inline F32  fWaterflowSpeed("Patches", "fWaterflowSpeed", 20.0f);
    }

    namespace MemoryManager
    {
        inline Bool bOverrideMemoryManager("MemoryManager", "bOverrideMemoryManager", true);
        inline Bool bOverrideScrapHeap("MemoryManager", "bOverrideScrapHeap", true);
        inline Bool bOverrideScaleformAllocator("MemoryManager", "bOverrideScaleformAllocator", true);
        inline Bool bOverrideRenderPassCache("MemoryManager", "bOverrideRenderPassCache", true);
        inline Bool bOverrideHavokMemorySystem("MemoryManager", "bOverrideHavokMemorySystem", true);
        inline Bool bReplaceImports("MemoryManager", "bReplaceImports", false);
    }

    namespace Warnings
    {
        inline Bool bTextureLoadFailed("Warnings", "bTextureLoadFailed", true);
        inline Bool bPrecomputedPathHasErrors("Warnings", "bPrecomputedPathHasErrors", true);
        inline Bool bRefHandleLimit("Warnings", "bRefHandleLimit", true);
        // キーの名前が b で始まるのは、元のとおり。
        inline U32 uRefrMainMenuLimit("Warnings", "bRefrMainMenuLimit", 800000);
        inline U32 uRefrLoadedGameLimit("Warnings", "bRefrLoadedGameLimit", 1000000);
    }

    namespace Debug
    {
        inline Bool bPrintDetailedPrecomputedPathInfo("Debug", "bPrintDetailedPrecomputedPathInfo", false);
        inline Bool bDisableTBB("Debug", "bDisableTBB", false);
    }

    // Data/SKSE/Plugins/EngineFixes.toml を読み、そのあと EngineFixesCustom.toml で上書きする(元と同じ順)。
    // ファイルが無ければ、既定値のまま。読めたファイルの数を返す。
    int Load();
}
