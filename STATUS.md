# Implementation status vs rev4
- Phase 0: DONE (docs/PROVENANCE.md; SkyrimSE.exe hash still to record)
- Phase 1: DONE (docs/SKYUI_SKSE_SURFACE.md; corrections to rev4 listed there)
- Phase 4/12 partial: scripts/*.psc declarations written; Form/Game additions pending merge gate
- Phase 6/7 partial: ModEventRegistry + IndexStore (engine-independent, smoke-tested)
- Phases 2,3,5,7(inject),8-11: NOT STARTED - need SkyrimSE 1.7.104 + Address Library + RE work.
  Per STOP rules, no guessed RVAs/hook sites were written.

## Blocker (2026-09-30)
Only Skyrim 1.5.97 is available locally; rev4 targets 1.7.104 (needs the exe + Format-5 Address Library).
Options: (a) supply 1.7.104 exe + Address Library; (b) develop/verify on 1.5.97 first (skse64 source and
version-1-5-97-0.bin available), forward-port to 1.7.104 later.

## Phase 2 result (2026-09-30)
- skyshim_loader.exe (CREATE_SUSPENDED + LoadLibraryW injection) + skyshim.dll (IAT hook on
  `_get_narrow_winmain_command_line`, fires on the game main thread after unpack, before game init).
- Verified by launching: 1.5.97 (E:\work\work_skyrim\skyrimSE) and 1.7.104 (H:\game\steam\...\Skyrim Special Edition)
  both log RUNTIME_LOADED_BEFORE_PAPYRUS=PASS / RUNTIME_LOADED_BEFORE_SCALEFORM_MENU=PASS.
  (1.7.104 takes ~10-30 s before the hook fires; log: Documents\My Games\Skyrim Special Edition\Skyshim\skyshim.log)
- Caveat: the PASS lines are asserted from hook position (before game main), not from observing the VM.
- Phase 3 next: Address Library missing at game Data\SKSE\Plugins for both. 1.5.97 copy is in
  mod_se\mods\0000(system)Address Library All in One\SKSE\Plugins\; set SKYSHIM_ADDRLIB_DIR to use it.
  1.7.104 versionlib-1-7-104-0.bin still needed.

## Phase 3 result (2026-09-30, Skyrim 1.5.97 only)
- Built build-se (preset se-1-5-97, CommonLibSSE MIT snapshot) via vcvars64 + `cmake --build build-se`.
- Launched with skyshim_loader.exe; log shows PASS for: REL_MODULE, ADDRESS_LIBRARY, KNOWN_ID_RESOLVE,
  MENU_MANAGER (RE::UI), INPUT_MANAGER, PAPYRUS_VM_POINTER. Address Library bin is now in skyrimSE\Data\SKSE\Plugins.
- Caveat: RUNTIME_LOADED_* remain asserted from hook position. 1.7.104 (build-ae, versionlib-1-7-104-0.bin) not yet verified.
- Next: Phase 4 — register SKSE.GetVersion* / Form.GetType natives (SKI_MAIN_SKSE_CHECK), verifying VM registration on 1.5.97 first.

## Phase 4 partial (2026-09-30, 1.5.97)
- src/papyrus/register.cpp: SKSE.GetVersion/Minor/Beta/Release/GetScriptVersionRelease (2.2.0, release 75) and Form.GetType
  registered via IVirtualMachine::RegisterFunction once RE::SkyrimVM impl exists (worker thread, after VM creation).
- Log: PAPYRUS_NATIVES_REGISTERED=PASS (registration call completed; NOT yet proof scripts can call them).
- SKI_MAIN_SKSE_CHECK NOT verified: needs SkyUI_SE.esp/bsa + compat .pex (compile scripts) and a save load to see
  SKI_Main not raising ERR_SKSE_*. Open risk: registration timing vs. script binding (thread-based, not a hook site).

## Phase 4 in-game check procedure (pending user action)
- natives now log `PAPYRUS_CALL SKSE.GetVersionRelease` / `Form.GetType` (first 20 calls) to skyshim.log.
- Existing Data\Scripts\{SKSE,Form,UI,...}.pex (from the old SKSE install) already declare these natives, so the compat .pex is
  not needed for this gate; the test only needs SkyUI enabled: mod_se\mods\0001(system)SkyUI 5 2 SE\SkyUI_SE.{esp,bsa}.
- Launch WITHOUT SKSE: build-se\skyshim_loader.exe "E:\work\work_skyrim\skyrimSE", enable SkyUI_SE.esp, load a save,
  wait ~30 s. PASS = PAPYRUS_CALL lines in the log and no "SKSE64 is not running" popup from SKI_Main.

## Phase 4 DONE + MO2 integration (2026-09-30, 1.5.97, MO2 profile Default)
- SKI_MAIN_SKSE_CHECK=PASS: no SkyUI error popup (was ERR 1/4 before; see fixes below).
- MO2: custom executable skyshim_loader.exe, Start in = <MO2 game dir> (skyrimSECK), Arguments empty; Address Library mod must be
  enabled in the active profile (per-profile!). Loader now waits for the game (MO2 tears down VFS otherwise); loader.log records cwd/exe.
- Corrections to earlier assumptions (Phase 1 census):
  * Utility.GetINIInt/GetINIFloat are NOT vanilla on 1.5.97 (unbound) -> implemented (Skyrim.ini then SkyrimPrefs.ini lookup).
  * SKSE also loads per-plugin translation files (Interface\Translations\<plugin>_<lang>.txt) into the GFx translator;
    without it SkyUI shows $MOD CONFIGURATION. Implemented in src/translation.cpp (reads %LOCALAPPDATA%\Skyrim Special Edition\plugins.txt,
    only after the Main Menu is open; importing earlier crashed). Loose files only (not BSA-hosted). Result: "MOD設定" shown.
- Crash diagnostics: vectored handler logs EXCEPTION module+offset to skyshim.log.
- Still unbound in Papyrus log: Form.RegisterForModEvent/RegisterForMenu/RegisterForKey/SendModEvent, UI.* (Phase 5/6). MCM page empty until then.
- Papyrus logging enabled by the user in Documents\...\Skyrim.ini ([Papyrus] bEnableLogging/bEnableTrace=1); backup Skyrim.ini.bak_skyuicompat.

## Phase 5/6/7 first cut (2026-09-30, 1.5.97, MO2 Default)
- Phase 6 events: Form.RegisterForModEvent/UnregisterForModEvent/SendModEvent/RegisterForMenu/UnregisterForMenu/RegisterForKey/UnregisterForKey
  (src/events/events.cpp; sinks installed once the Main Menu is open). Log: EVENT_SINKS_INSTALLED=PASS.
- Main-thread pump: src/mainthread.cpp hooks the call to Main::Update (SE 1.5.97: ID 35565 + 0x748, byte E8 verified before patching).
  Log: MAIN_THREAD_HOOK=PASS. AE flavour: not installed (site unverified).
- Phase 5 UI natives: src/papyrus/ui_api.cpp (IsMenuOpen, IsTextInputEnabled, Set*/Get*/Invoke* incl. arrays). Writes/invokes run on the
  main thread; Get* run on the calling thread (same as SKSE, small race risk).
- Phase 7 _global.skse: src/scaleform/inject.cpp wraps every UI::menuMap creator and injects skse into the new movie.
  Implemented: version{major,minor,beta,releaseIdx}, plugins{}, Log, SendModEvent, AllowTextInput, OpenMenu, StoreIndices, LoadIndices.
  Stubs (log SKSE_JS_STUB_CALLED once): StartRemapMode, GetLastKeycode, GetLastControl, GetMappedKey, ShowOnMap, RequestActivePlayerEffects,
  ForceContainerCategorization, ExtendData, ExtendAlchemyCategories, EnableMapMenuMouseWheel, ExtendForm.
- Result (user, in game): System menu shows "MOD設定" and the SkyUI page lists its settings. Papyrus log: 0 Unbound natives, 0 errors.
- Not yet verified: MCM interaction (sliders, menus, colour, text, keymap), Favorites hotkeys, HUD widgets, save->load.
- Next: Phase 8 (Input: StartRemapMode/GetLastKeycode/GetMappedKey, Input.GetMappedControl), Phase 9 (ExtendData for Inventory/Container/
  Barter/Gift/Favorites/Magic), Phase 10 (Crafting), Phase 11 (Active Effects, Map).

## Translation keys with differing case (2026-09-30)
- Symptom: MCM page name "$General" stayed untranslated although the translation table held "$General"=一般的.
- Cause: the wide string pool (BSFixedStringW) keeps the FIRST created spelling and treats other spellings as equal; the GFx text lookup needs
  the exact spelling. Vanilla stores "$GENERAL"/"$ARMOR"/"$MAP"/"$MAGIC"/"$OFF"/"$GROUP"; importing after vanilla left the vanilla spelling.
  SKSE imports before vanilla, so the mod's spelling wins there.
- Fix (src/translation.cpp): if an existing entry has a different spelling, erase it, then insert the mod's spelling (log TRANSLATION_KEY_REPLACED).
- Known limit: translated VALUES that differ only in case from a string already in the pool show the pool's spelling (e.g. "GROUP" for "Group").
- Debug aids kept but switched off: scaleform TranslateProbe (hidden TextField round trip), engine DumpTranslations.

- UPDATE (final translation approach): the erase-and-reinsert fix broke vanilla UI ("$MAGIC"/"$MAP" showed untranslated on the tween menu).
  Now keys/values are built with BSScaleformTranslator::GetCachedString (case-preserving, as SKSE does) and inserted as separate entries,
  so vanilla "$MAGIC" and SkyUI "$Magic" coexist. Log: TRANSLATION_KEY_COLLAPSED appears only when the cache folded a key into an existing entry
  (its value is then taken from the mod). Verified in game: tween menu and MCM page names both translated.

## Phase 8 first cut + Math (2026-09-30)
- skse.StartRemapMode(target) / skse.GetLastKeycode(reset) implemented (src/events/events.cpp StartRemap/LastKeycode; wired in src/scaleform/inject.cpp).
  The next key/mouse press (after 250 ms) calls target.EndRemapMode(keyCode) on the main thread. Keyboard = scancode, mouse = 256 + id. Gamepad: not yet.
  Verified in game by the user: MCM key mapping works (before: the MCM froze in remap mode because the stub never called EndRemapMode).
- Math.LeftShift/RightShift/LogicalAnd/LogicalOr/LogicalXor/LogicalNot implemented (SKSE additions; Papyrus log showed Unbound "LogicalAnd",
  used by SKI_FavoritesManager). Not yet verified in game.
- Still stubbed (logged once when called): GetLastControl, GetMappedKey, ShowOnMap, RequestActivePlayerEffects, ForceContainerCategorization,
  ExtendData, ExtendAlchemyCategories, EnableMapMenuMouseWheel, ExtendForm. Inventory already shows the SkyUI layout (user).

## User verification (2026-09-30, 1.5.97, MO2 Default)
- Working: MCM (pages, options, key mapping), Favorites menu (SkyUI layout, groups), Inventory (SkyUI layout, all columns/filters the user tried),
  Magic menu, Container menu. Papyrus log: no Unbound natives, no script errors. skyshim.log: no EXCEPTION.
- Observation: skse.ExtendData / ForceContainerCategorization (called from ItemMenu.as lines 48-49 during SWF init) never reached the stub, which
  suggests the SWF runs them before our injection (injection happens right after the menu creator returns). ExtendData data (formType, subType,
  weaponType, armorType, material, ...) is therefore not provided; verify columns like Type/Material in Inventory/Container.
- Not yet verified: HUD widgets, active effects widget (RequestActivePlayerEffects is a stub), Map (mouse wheel / ShowOnMap stubs), Crafting/Alchemy
  categories, Barter/Gift menus, save -> load with events re-registering, 1.7.104.

## Phase 11 (part): Active Effects (2026-09-30)
- skse.RequestActivePlayerEffects implemented in src/scaleform/inject.cpp (player->GetActiveEffectList(); fields id=usUniqueID, duration, elapsed,
  magnitude, effectFlags, archetype, actorValue, resistType; skips kInactive/kDispelled/kHideInUI). Verified by the user: HUD active effects widget works.
- Remaining stubs: GetLastControl, GetMappedKey (unused by current SkyUI), ShowOnMap, EnableMapMenuMouseWheel, ForceContainerCategorization,
  ExtendData, ExtendAlchemyCategories, ExtendForm.

## Second PC verification (2026-10-01, Skyrim 1.5.97, game dir D:\work\skyrimSEFix)
- Build on a second PC works with VS 2022 (toolset 14.44), vcpkg (spdlog, rsm-binary-io), Ninja. IMPORTANT: use the SAME MSVC toolset as the one
  vcpkg used for the libraries: `vcvars64.bat -vcvars_ver=14.44`. With the older 14.38 toolset the link fails
  (unresolved __std_find_first_of_trivial_pos_1 in spdlog.lib).
- Crash at the main menu was inside EngineFixes.dll (SSE Engine Fixes, a SKSE plugin loaded by its preloader without SKSE):
  skyshim.log showed EXCEPTION code=C0000005 module=...\EngineFixes.dll. Removing EngineFixes.dll (and its preloader d3dx9_42.dll) fixed it.
  Generic SKSE plugins are out of scope; whether the cause is a missing SKSE interface or a conflict with our Main::Update hook is NOT determined.
- Alchemy (crafting) menu shows the SkyUI layout (user), although ExtendAlchemyCategories is still a stub.
- Map menu: user confirms the SkyUI map menu works (second PC). EnableMapMenuMouseWheel / ShowOnMap are still stubs, so mouse-wheel zoom and
  "show on map" from the location finder were not separately verified.
- User check (second PC): Barter works; map mouse-wheel zoom works; location finder marks the selected icon but the map does NOT move to it
  (ShowOnMap is still a stub: skse.ShowOnMap(index) should centre the map camera on mapMarkers[index]; no verified engine call known yet).
  EnableMapMenuMouseWheel is also a stub, yet wheel zoom works in this setup (so the stub is not the cause of any visible problem).

## Finding: SKSE API surface used by SkyUI is larger than the Phase 1 census (2026-10-01)
Method: compile all SkyUI-Community/source/scripts/*.psc against vanilla CK sources + scripts/additions only
(work dir must contain the patched Form/Game/Utility/Math/Spell psc and must be the CURRENT directory; a vanilla Form.psc in the cwd wins otherwise).
Result: 10 of 12 scripts compile. SKI_FavoritesManager (and SKI_ConfigMenu, which depends on it) need more SKSE additions:
- New type: EquipSlot (script class + engine-side VM type registration; used for `as EquipSlot` casts and Spell.GetEquipType()).
- Spell.GetEquipType(); Weapon.GetWeaponType(); Armor.GetSlotMask(); Form.GetName().
- Actor.GetWornForm(int), GetEquippedObject(int), EquipItemEx(...), UnequipItemEx(...), EquipItemById(...), GetEquippedItemId(int), GetWornItemId(int).
None of these natives is implemented by the runtime yet. They are used when a favorites GROUP is equipped (hotkey / menu "use group"), so group
equipping is expected to fail with "Unbound native function" (not yet tested by the user; earlier tests covered only the favorites menu/groups UI).
The *ById / *ItemId functions rely on per-item IDs that SKSE's ExtendData provides (ExtendData is a stub), so Phase 9 and these natives are linked.

## Rename: skyui_compat -> Skyshim (2026-10-01)
- Project name is now **Skyshim** (a thin compatibility shim that lets SkyUI run without SKSE).
- Renamed: CMake project/targets (skyshim.dll, skyshim_loader.exe), C++ namespace (skyshim), log folder
  `Documents\My Games\Skyrim Special Edition\Skyshim\skyshim.log` (was SkyUICompat\skyui_compat.log), env var SKYSHIM_ADDRLIB_DIR,
  vcpkg.json name, comments and docs. Older entries in this file that mention skyui_compat were rewritten to the new names.
- MO2: re-register the executable (Binary = build-se\skyshim_loader.exe). The loader looks for skyshim.dll next to itself.

## Favorites equip natives + script build fixes (2026-10-01)
- Implemented in src/papyrus/equip_api.cpp (UNTESTED in game): Form.GetName, Weapon.GetWeaponType, Armor.GetSlotMask, Spell.GetEquipType,
  Actor.GetWornForm/GetEquippedObject/GetEquippedItemId/GetWornItemId/EquipItemEx/EquipItemById/UnequipItemEx, Game.IsObjectFavorited,
  Input.GetMappedControl. Item IDs are always 0 (ExtendData is a stub), EquipItemById ignores the id.
- Open risk: the engine may not know "EquipSlot" as a VM object type (Spell.GetEquipType returns a BGSEquipSlot form); check `as EquipSlot` in game.
- scripts: added additions/{Actor,Armor,Weapon,Spell}.txt, EquipSlot.psc, Form.GetName. build_pex.ps1 now verifies that the additions are present
  in the generated .pex and can compile all SkyUI scripts (-SkyUISource); all 12 SkyUI scripts compile with vanilla + additions.
- BUG FIXED in the build script: (1) Japanese comments made the Papyrus compiler drop following declarations -> comment lines are stripped from the
  compile copies; (2) a vanilla Form.psc in the current directory beat the patched one -> work dir is now the temp dir (PROBLEMS.md 18-20).
  .pex files built with the previous build_pex.ps1 (commits 4e2467c .. 9b99750) may lack the additions: rebuild them and redo the clean-environment test.

## Rename: compat_scripts -> scripts (2026-10-01)
- The folder `compat_scripts` is now `scripts` (Skyrim's own folder is also called Scripts). The word "compat" came from the old project name and
  no longer fits; documentation and comments now say "Skyshim" instead of "互換ランタイム". C++ constants kCompat* became kReported*.
- Build the scripts with `scripts\build_pex.ps1` (see docs\BUILD.md section 8).

## Clean environment verification (2026-10-01, second PC)
- Game folder D:\work\skyrimSEFix with no SKSE scripts; Skyshim Scripts MOD built by scripts\build_pex.ps1 (13 .pex, additions verified) in MO2
  (D:\work\mod_se\mods\Skyshim Scripts\Scripts). User reports it works: SkyUI starts without SKSE .pex files (A1 achieved for the features the
  runtime of that run implemented). The log of that run shows the OLD runtime ("skyui_compat runtime 0.1.0"), i.e. a DLL built before the rename and
  before the favorites equip natives, so those natives are still untested. Map location finder calls ShowOnMap/GetMappedKey/GetLastControl stubs.

## Input completed (2026-10-01)
- skse.GetLastKeycode(isKeyDown): the argument means "last key pressed (true) / released (false)", NOT "reset" (my earlier reading was wrong).
  Tracks the last down and up key codes and control names; skse.GetLastControl(isKeyDown) returns the control name; skse.GetMappedKey(control, device, context)
  returns the key code or -1. Gamepad buttons now map to SKSE codes 266-281 (table in src/events/events.cpp), so MCM key remapping accepts the gamepad
  (only while the gamepad is the active device, like SKSE). Input.GetMappedControl uses the same table. EnableMapMenuMouseWheel is a no-op on purpose.
- Still stubs: ShowOnMap, ExtendData, ForceContainerCategorization, ExtendAlchemyCategories, ExtendForm.

## ExtendData first cut (2026-10-01) - UNTESTED in game
- User report: in the Q (favorites) menu the A/D keys did not move between groups, and items could not be added to groups.
- Cause 1: SkyUI's InputDelegate builds details.skseKeycode from skse.GetLastKeycode(true) / GetLastControl(true); our input sink must run BEFORE the
  menu's input handling -> the sink is now prepended to the BSInputDeviceManager event source (PrependEventSink). The earlier GetLastKeycode also
  cleared the value on read and GetLastControl was a stub.
- Cause 2: favorites group assignment reads assignedEntry.formId / itemId, which come from SKSE's ExtendData. Implemented in src/scaleform/extend_data.cpp:
  vtable hook of IMenu::ProcessMessage (index 4) for Inventory/Container/Barter/Gift/Favorites menus; after the original runs, each list item's AS object gets
  formType, formId, itemId(=0), keywords, armor partMask/weightClass, weapon fields, ammo/potion/book flags, soul gem sizes, then
  skyui_itemDataProcessed is reset and the list's InvalidateData() is called so SkyUI reprocesses it.
- Finding: menus call skse.ExtendData / ExtendAlchemyCategories / EnableMapMenuMouseWheel inside InitExtensions(), which the engine runs while the menu is
  created, i.e. BEFORE our _global.skse injection, so those calls never reached us. InitExtensions must not be re-invoked (it registers callbacks), so
  extend data is treated as always enabled for the hooked menus. ForceContainerCategorization, ExtendAlchemyCategories, MagicMenu data: still TODO.

## Audit of what SkyUI still expects from SKSE (2026-10-01)
Method: decompiled all 48 SkyUI SWFs (FFDec) and grepped every `skse.` call; then read the data setters to see which entry fields SKSE used to provide.
- skse.* calls in the SWFs = the ones already known (no new API). Implemented: SendModEvent, GetMappedKey, GetLastControl/GetLastKeycode, AllowTextInput,
  OpenMenu, Log, StoreIndices/LoadIndices, StartRemapMode, RequestActivePlayerEffects, EnableMapMenuMouseWheel (no-op). Not implemented: ShowOnMap,
  ExtendAlchemyCategories, ForceContainerCategorization (see below); ExtendData is implemented through menu hooks, not through the call.
- ExtendData now also covers: MagicMenu (spells/shouts/powers/effects: formType, formId, keywords, school, skillLevel, archetype, delivery, actorValue,
  castType, magicType, magnitude, duration, area, spellType, equipSlot) and, for potions/scrolls/ingredients in item lists, the same magic fields plus
  useSound (SkyUI uses it to tell food from drinks). SkyUI's fixSKSEExtendedObject() maps subType->school/weaponType and magicType->resistance, so both names are set.
- Crafting menus (alchemy, smithing, enchanting, cooking ...): NOT extended. Each sub-menu keeps its own engine list and CommonLib offers no safe way to map
  an AS entry to its form; guessing by name is unreliable. Alchemy still shows the SkyUI layout.
- ForceContainerCategorization: undecided. A diagnostic logs DIAG_FILTERFLAG (menu, item, form type, filterFlag) for the first container items;
  if every item has the same/zero filterFlag, categories in the container menu will not filter and the flag must be computed natively.
- ShowOnMap: MapCamera internals are unknown in CommonLib (unk fields only), so no verified way to move the map camera. Left as a stub.

## Container categorization decided (2026-10-02)
- User confirmed in game: container categories filter the items correctly, the magic menu columns (school / level) and the potion details show.
  => ForceContainerCategorization is NOT needed (the engine already provides filterFlag); the diagnostic was removed. The call stays a harmless stub.
- Remaining stubs/limits: ShowOnMap (map camera internals unknown), ExtendAlchemyCategories, crafting-menu extended data, ExtendForm (unused by SkyUI).

## ShowOnMap, alchemy categories, crafting extended data (2026-10-02) - UNTESTED in game
- Found: SKSE's own source (src\skse\...\Hooks_Scaleform.cpp, kept as a behaviour reference) shows how each was done, and CommonLib has the needed structures.
- ShowOnMap(index): same as SKSE - marker index -> mapMarkers[index].ref -> RefHandleUIData message (UI_MESSAGE_TYPE::kUpdate) to "MapMenu".
- Crafting extended data (src/scaleform/extend_data.cpp ExtendCrafting): hook of CraftingMenu::ProcessMessage; sub-menu type found by its vtable
  (ConstructibleObjectMenu: recipes[i].constructibleObject->createdItem; SmithingMenu: recipes[i].item; AlchemyMenu: ingredientEntries[i].ingredient).
  The AS entryList and the native array are assumed to be in the same order; if the counts differ nothing is added (log CRAFTING_COUNT_MISMATCH).
  EnchantConstructMenu is not extended (SKSE did not extend it either).
- ExtendAlchemyCategories: instead of rewriting the arguments of SetCategoriesList (SKSE), the category entries (named after the effects) are fixed after the
  fact: the icon (beneficial / harmful / other) is set from the effect's archetype and detrimental flag, found by matching the effect name against the
  ingredients' effects (FixAlchemyCategories). Assumes craftingMenu.InventoryLists.CategoriesList.entryList exists.
- ForceContainerCategorization / ExtendData / ExtendAlchemyCategories / ExtendForm as skse.* calls are intentional no-ops now (the stub logging was removed).

## Crash after the second game load (2026-10-02, second PC)
- ShowOnMap moves the map, alchemy categories and crafting data work (user). Then the game crashed: EXCEPTION C0000005 at SkyrimSE.exe+0x289D3C, right after a
  second WidgetLoader.loadWidget (i.e. a second save load).
- That address is inside the 32-byte function at +0x289D30 (Address Library id 19154): `mov rcx,[rcx+40h]; test; je; mov rax,[rcx]; jmp [rax+0E8h]`.
  The jmp faulted: the object at this+0x40 had a dangling vtable pointer (use after free).
- Suspected cause (not yet confirmed): our ProcessMessage hooks touch a menu's list/sub-menu after the original ProcessMessage returned, also while the menu is
  being hidden/destroyed (save load). Mitigation: the hooks now run only while UI::IsMenuOpen(menu) is true. The crash logger now also prints return addresses
  found on the stack (STACK[n] SkyrimSE.exe+0x... / skyshim.dll+0x...) so the next crash shows the call path.
- Ask the user: which operation crashed (second load? closing a menu? exiting?), and whether it repeats.
- Result (user, second PC): the same operation no longer crashes after the IsMenuOpen guard. Tools added: tools\addrlib_lookup.ps1 (RVA -> Address Library id) and
  tools\disasm.bat (dumpbin disassembly of SkyrimSE.exe). See docs\PROBLEMS.md problem 21.

## Skyrim 1.7.104 (AE flavour, build-ae) - stages 1 and 2 (2026-10-02)
- build-ae builds (preset ae-1-7-104). CommonLib patched (third_party\CommonLibSSE-NG-MIT\include\REL\ID.h): Address Library format 5 (versionlib-1-7-104-0.bin):
  header = format(4) version(16) name(64 fixed) pointerSize(4) reserved(4) count(8, = max id + 1), then 4-byte offsets for id 1..count-1 (0 = absent).
  Verified: RELOCATION_ID(514178, 400327) -> UI singleton valid (id-1 indexing).
- Game exits at once (exit code 0) inside a Remote Desktop session (even without our DLL): the game asks GetSystemMetrics(SM_REMOTESESSION). skyshim.dll now hooks
  that call (IAT) and answers 0 (REMOTE_SESSION_HIDE=PASS). This replaces hide_remote_desktop.dll (SKSE plugin) for our runtime.
- SkyrimVM layout: impl is at +0x210 on 1.7.104 (CommonLib says +0x200). skyshim::VMImpl() in src\vm_layout.h. PAPYRUS_NATIVES_REGISTERED=PASS.
- Result on 1.7.104 main menu: ADDRESS_LIBRARY, MENU_MANAGER, INPUT_MANAGER, PAPYRUS_VM_POINTER, PAPYRUS_NATIVES_REGISTERED, SKSE_JS_INJECT (36 creators),
  7 x EXTEND_DATA_HOOK, EVENT_SINKS_INSTALLED all PASS. MAIN_THREAD_HOOK is still SKIPPED on AE (call site must be found).
- 1.7.104 main-thread hook: ID 36564 + 0xC3D (call 0x141082490 followed by `mov rcx,[rip+x]`), found by disassembly (tools\disasm.bat) by matching the 1.5.97 shape
  (three no-argument calls, the last one hooked). The earlier guess ID 36564 + 0xC26 (known 1.6.x offset) is a call with arguments on 1.7.104 and crashed.
  MAIN_THREAD_HOOK=PASS; game stays up at the main menu with all hooks installed. Next: in-game test of SkyUI through MO2 (mod_ae17).
- 1.7.104 translations: CommonLib's GetCachedString ID (AE 69188) is absent (offset 0) in versionlib-1-7-104-0.bin and the call jumped to SkyrimSE.exe+0 under MO2 (plugins with
  translation files enabled). The equivalent wide-string function is ID 443410 (RVA 0xEB1D20; found by matching the 1.5.97 prologue). translation.cpp::GetCachedStringFor picks the ID per flavour.
- 1.7.104 Papyrus member natives: under MO2 the Papyrus log showed "Unable to call RegisterForModEvent - no native object bound to the script object" (static natives such as
  SKSE.GetVersionRelease worked). Cause: CommonLib's Internal::VirtualMachine::GetSingleton() (used by Variable::Unpack -> Object::Resolve) and SkyrimVM::SendAndRelayEvent read
  SkyrimVM::impl at the 1.5.97 offset (+0x200); on 1.7.104 it is +0x210, so the VM was null and Unpack<TESForm*> returned null. Added SkyrimVM::GetImpl() to CommonLib and used it there.
- 1.7.104 (second PC, MO2): after enabling the "Skyshim Scripts" MOD, Papyrus.0.log shows no more "Cannot open store" / "Method ... not found" and "Registered SKY UI at MCM." appears.
  Only Spell.GetEquipType remained: "Native function GetEquipType in empty state does not match existing signature on linked type SPELL" because the engine does not know the VM object type
  "EquipSlot" (it was the open risk noted earlier; never implemented). Fix: a_vm->RegisterObjectType(FormType::EquipSlot, "EquipSlot") before registering the equip natives (equip_api.cpp).
- 1.7.104 (second PC): with c893552 (register EquipSlot + resolve it by ID and by name, with the EQUIPSLOT_TYPE log line) the GetEquipType signature error is gone from Papyrus.0.log.
  The registration alone (c6aef97) was not enough; resolving the type right after registering is what fixed it. Kept as a required step (equip_api.cpp). In-game check of spell hand slots in favorites groups: pending.

## 1.7.104: favorites groups do not work (2026-10-03) - diagnostics added
- User (second PC, MO2): MCM, translation, inventory, favorites display, crafting, map (wheel, F key to move), HUD widget all work. In the favorites menu the A/D keys do not switch groups and
  items cannot be assigned to groups (same symptom as on 1.5.97 before ExtendData / the input sink fix; see "ExtendData first cut").
- Two candidate causes: (1) input: the BSInputDeviceManager sink or ButtonEvent layout on 1.7.104, so skse.GetLastKeycode returns 0; (2) ExtendData: FavoritesMenu::favorites / ItemList layout on 1.7.104,
  so formId is never set on the entries. Added log lines: DIAG_INPUT_BUTTON, DIAG_GETLASTKEYCODE, DIAG_ITEMLIST, DIAG_FAVORITES (first few occurrences only).
- Local run (this PC, game folder launch, no MO2, so no SkyUI Papyrus scripts): DIAG_ITEMLIST shows the inventory ItemList layout is correct on 1.7.104 (items=15, valid form pointers/formId);
  keyboard button events reach the input sink (DIAG_INPUT_BUTTON device=0). No DIAG_FAVORITES line: the favorites menu was not opened in that run, or ExtendFavorites was never reached.
  This run cannot judge groups (they need SKI_FavoritesManager). Next diagnostics: DIAG_FAV_MSG (messages seen by the FavoritesMenu hook), keyboard button events up to 80, GetLastKeycode on change.
- Result of the diagnostics (local PC via MO2, 1.7.104): input is fine (GetLastKeycode returns 30/32 for A/D), FavoritesMenu hook receives kShow/kUserEvent/kInventoryUpdate, but
  ExtendFavorites is never reached: the IsMenuOpen guard (added 2026-10-02 for the crash) is false for FavoritesMenu even while it is open (no kOnStack flag), and false for every
  menu at kShow. Replaced the guard: kShow passes unconditionally; other messages require UI::GetMenu(name) == this menu; always require uiMovie (problem 26). This regression also
  applies to the 1.5.97 build -> re-test favorites groups on both.
- Crash of problem 21 identified: the faulting function (1.5.97 +0x289D30) sits in slot 29 of the vtables of TESObjectREFR/Actor/PlayerCharacter/Projectile... (found with the new
  tools\vtable_lookup.ps1) = TESObjectREFR::GetObstacle() -> data.objectReference->GetObstacle(). A stale object reference after reload, not menu code; the IsMenuOpen guard was
  unrelated to it (its "success" was one non-reproduction). Skyshim holds no form pointers across loads as far as reviewed.
- Root cause of A/D in favorites on 1.7.104 (local PC log): GetLastKeycode and GetMappedKey are fine, initControls/pushGroupItems/finishGroupData/updateGroupData all reach the SWF,
  but DIAG_FAV_AS shows _leftKeycode=-1/_rightKeycode=-1: SkyUI reads them in SetPlatform via GlobalFunctions.getMappedKey, which returns -1 when _global.skse is undefined, and
  the engine calls SetPlatform during menu creation, before our creator-wrapper injection. On 1.5.97 the A key arrives as the "Left" user event (navEquivalent LEFT), masking it; on
  1.7.104 it arrives as "Strafe Left". Fix: call menu->RefreshPlatform() right after injecting skse (problem 27).
- Groups still did not take items after the A/D fix (user). Log: F -> A/D -> E runs the whole chain (SKIFM_groupAdd -> OnGroupAdd -> updateGroupData), so the data is the problem:
  (1) our itemId was always 0 and SkyUI's GroupDataExtender treats 0 as an empty slot; (2) skse.SendModEvent ignored the 4th argument (sender formId), so OnGroupAdd stored None.
  Implemented SKSE's scheme from skse64 source: itemId = CRC32(display name, formID & 0xFFFFFF) (src\item_id.cpp), used by ExtendData, GetEquippedItemId/GetWornItemId and
  EquipItemById (finds the matching extra list); SendModEvent resolves the formId to a TESForm sender (problem 28).
- User confirmed on 1.7.104 (local PC, MO2): favorites group register (F -> A/D -> E), group view (Space -> A/D) and group use work with the itemId/SendModEvent fix (problem 28).
  Diagnostics (DIAG_*, UI_INVOKE, CM_DIAG, input/menu-event traces) are now off by default: enabled by a diag.txt file in the Skyshim log folder or the SKYSHIM_DIAG environment
  variable; skyshim.log starts with DIAG=on/off. Always-on lines kept: EQUIPSLOT_TYPE, EXTEND_DATA_HOOK, VM_DIAG (only when the VM is not found).
- 1.5.97 (local PC, MO2 mod_se) crashed again while the user tested favorites groups: EXCEPTION at a heap address, STACK[0]=SkyrimSE.exe+0x283EB1 = return address of
  `call [rax+0E8h]` on rdi (TESObjectREFR vtable slot 29 = GetObstacle) inside ID 19100, reached from the main loop (0x5AF972/0x5ACC0A) during cell/reference processing after an
  autosave + OnCellLoad. Same family as problem 21 (dead reference). Suspect in Skyshim: EquipItemEx/EquipItemById/UnequipItemEx called ActorEquipManager::EquipObject with
  queueEquip=false, applyNow=true from the Papyrus thread (SKSE passes sound, preventUnequip, false, false / unequip: true, preventEquip, true, false). Changed to SKSE's values and
  added always-on EQUIP log lines (first 30). Not confirmed as the cause; no repro steps yet.
- Re-run on 1.5.97 (local PC, diag.txt on, build with the SKSE-style equip flags): crafting menu, favorites group register (updateGroupData x2) and group use
  (EQUIP EquipItemById form=00012EB7 slot=1, form=000261C0 slot=0) ran; game exited normally, no EXCEPTION. The crash of problem 21 did not reproduce (single run; not conclusive).
  DIAG_FAV_AS at kShow now shows _leftKeycode=30/_rightKeycode=32 on 1.5.97 as well (RefreshPlatform fix).
- User confirmed on 1.5.97 (local PC): group use equipped the items to both hands, and A/D + F -> A/D -> E group register work as displayed. Problems 26-28 are now verified on
  both 1.5.97 and 1.7.104. Open: problem 21 crash (not reproduced after the equip-flag change; cause unconfirmed).

## Skyrim LE (1.9.32.0.8, 32-bit TESV.exe) - stage L1 bootstrap (2026-10-03)
- Environment: MO2 instance "Skyrim LE" -> E:\work\work_skyrim\skyrimLE (normal image: no .bind section, base 0x400000, no ASLR; has Papyrus Compiler + Data\Scripts\Source).
  H:\game\steam\steamapps\common\Skyrim\TESV.exe is the Steam DRM image (.bind). SkyUI LE (5.1) is NOT available anywhere locally (mod_le\mods is empty) -> user must provide it.
- Reference: SKSE 1.7.3 source at E:\work\work_skyrim_backup\skse_1_07_03\src\skse (license note only excludes the "Skyrim Online team"). Used for fixed addresses and layouts; no files copied.
- New tree le/ (no CommonLib, no vcpkg): CMake option SKYSHIM_LE=ON (preset le-1-9-32, build-le, must run under vcvarsamd64_x86.bat / vcvars32.bat).
  Targets: skyshim_loader_le.exe (CREATE_SUSPENDED + remote LoadLibraryW, waits for exit) and skyshim_le.dll.
- skyshim_le.dll: IAT hooks on GetSystemTimeAsFileTime / GetStartupInfoA (SKSE steam-loader technique) -> first call rewrites the `call WinMain` at 0x00F56831 to OnWinMain,
  which logs and runs engine::Init before the original WinMain (0x0069D1D0). GetSystemMetrics(SM_REMOTESESSION) is answered with 0 like the SE build. Crash logger with STACK lines (Esp).
- Result (local, direct launch, no SkyUI): DIAG=off, IAT_HOOK ...=1, WINMAIN_HOOK=PASS from=GetStartupInfoA, RUNTIME_VERSION=1.9.32.0 image=normal base=00400000,
  RUNTIME_LOADED_BEFORE_PAPYRUS=PASS, KNOWN_ADDRESS_CHECK=PASS; the game continues to the main menu.
- Plan: L2 Papyrus natives (hook the game's RegisterPapyrusFunctions call at 0x008D7A40+0x98B; own 32-bit VM declarations), L3 _global.skse at movie load
  (0x00A60C80 InstallHooks site, i.e. SKSE's LoadMovie-time injection), L4 translation/events/UI natives, L5 extend data (fixed-address ctor hooks), L6 .pex via LE compiler, L7 MO2 LE + SkyUI 5.1.
- L2 design notes (from SKSE 1.7.3 source, for the next session): hook site `call RegisterPapyrusFunctions(VMClassRegistry**)` at 0x008D7A40+0x098B (target 0x008F9720);
  VMClassRegistry vtable: RegisterFunction = slot 0x17, SetFunctionFlags = 0x19, QueueEvent = 0x22, GetHandlePolicy = 0x2B; IFunction has 22 virtuals (Run is the last);
  NativeFunctionBase layout 0x2C (+0x08 fnName, +0x0C className, +0x14 retnType, +0x18 ParameterInfo{Entry* data,u16 numParams,u16}, +0x2C callback), engine ctor 0x00C46C00
  (fnName, className, isStatic, numParams), dtor 0x00C46AD0, Impl_Invoke 0x00C46CB0, Impl_GetParam 0x00C46F50, Impl_Fn10 0x00C46B10, Impl_Fn12 0x00C46F60; objects must be
  allocated on the form heap (FormHeap_Allocate, GameAPI.cpp). VMValue = {u32 type; union data} (8 bytes; String=2 Int=3 Float=4 Bool=5, Identifier=1 -> VMIdentifier* with
  +0x10 handle); VMState +0x00 argList, +0x1C numArgs; StringCache::Ref = {const char* data} ctor 0x00A511C0 Set 0x00A51210 Release 0x00A511B0; g_skyrimVM -> GetClassRegistry.
  Form arguments: VMValue identifier -> handle -> (*g_objectHandlePolicy)->IsType/Resolve; type id of a form class from registry->GetFormTypeClass(formType).
- Usage limit reached (2026-10-03): stopped after L1. Not started: L2 (natives), L3 (_global.skse at 0x00A60C80 InstallHooks), L4-L7. SkyUI LE 5.1 still needed from the user.

## Skyrim LE - stage L2 first milestone: Papyrus natives registered (2026-10-03)
- New files: le/game/types.h (MemberFn thiscall thunks, form heap 0x01B418B0 Allocate 0x00A48D60 / Free 0x00A487B0, BSFixedString ctor 0x00A511C0 / Set 0x00A51210 / Release 0x00A511B0,
  TESForm minimal with GetFormType via vtable slot 0x15), le/game/vm.{h,cpp} (IObjectHandlePolicy at 0x01BA7008, VMValue, VMIdentifier lock/refcount, VMClassInfo,
  VMClassRegistry vtable in SKSE declaration order, SkyrimVM at 0x012E568C with registry at +0x100, IFunction (refCount at +0x04) / NativeFunctionBase 0x2C / NativeFunction 0x30
  using the engine ctor 0x00C46C00), le/papyrus/native.h (variadic Native<Base,R,Args...> replacing SKSE's NativeFunctionN; Unpack/Pack/PackHandle like PapyrusArgs.cpp),
  le/papyrus/register.{h,cpp} (rel-call hook at 0x008D7A40+0x98B -> RegisterPapyrusFunctions 0x008F9720, verified before patching).
- Registered so far: SKSE.GetVersion/Minor/Beta/Release/GetScriptVersionRelease, Form.GetType, Math.LeftShift/RightShift/LogicalAnd/Or/Xor/Not, StringUtil.GetLength/Substring.
- Result: PAPYRUS_HOOK=PASS site=008D83CB, PAPYRUS_NATIVES_REGISTERED=PASS registry=1076E9D0; the game keeps running. Calls not yet exercised (needs SkyUI LE scripts or a test .pex).
- Pitfalls hit: static_assert on layouts caught two mistakes (TESForm had no vptr slot; IFunction's refCount at +0x04 was missing).

## Skyrim LE - stage L3 first milestone: _global.skse injected at movie load (2026-10-03)
- le/game/scaleform.h: ScaleformHeap (0x01B40E3C; Allocate slot 0x0A, Free slot 0x0C), GFxValue (0x10 bytes; ObjectInterface member functions at the SKSE addresses:
  HasMember 0x00920C50, SetMember 0x00920D20, GetMember 0x00923960, Invoke 0x00922ED0, PushBack 0x00920EF0, GetArraySize 0x00920E80, GetElement 0x00923AD0,
  AddManaged 0x00921DA0, ReleaseManaged 0x00922660), GFxFunctionHandler (vtable + refCount, Scaleform heap), GFxMovieView vtable (CreateObject 0x0D, CreateFunction 0x0F,
  SetVariable 0x10, GetVariable 0x11, Invoke 0x16).
- le/scaleform/inject.cpp: jmp at 0x00A60C80+0xB8 (bytes 8B 52 6C 50 8B CE verified) -> naked trampoline -> InstallHooks(GFxMovieView*) creates _global.skse with
  version{1,7,3,releaseIdx 75}, plugins{}, Log, and name-logging stubs for the other SKSE functions. Unlike the SE build this is the SKSE timing (before SetPlatform/InitExtensions).
- Result: SCALEFORM_HOOK=PASS site=00A60D38, SKSE_JS_INJECT=PASS for the 6 main-menu movies; game keeps running.

## Skyrim LE - stage L4: main-thread pump, Papyrus events, UI/Utility/Input natives, translations, real skse.* (2026-10-03)
- le/hook.{h,cpp}: WriteCall (verifies E8 + expected target before patching rel32).
- le/mainthread.cpp: call at 0x00A5D370+0x808 (UIManager::ProcessEventQueue 0x00A5C270) -> runs queued std::function tasks each frame (SKSE Hooks_UI.cpp site).
- le/events/events.cpp: registrations keyed by event/menu/key (handle AddRef/Release like SKSE), IFunctionArguments + VMClassRegistry::QueueEvent delivery
  (Output::Resize 0x008C2A70), MenuOpenCloseEvent sink on MenuManager+0x004, InputEvent sink on 0x01B2E724, SKSE keycodes (mouse 256+, gamepad 266+),
  remap mode (PlayerControls+0x40 / MenuControls+0x42, EndRemapMode invoked on the next key), sinks installed from the PlayerControls ctor call at 0x0069C82F.
- le/translation.cpp: GFxLoader ctor call at 0x0069D1D0+0x7D7 -> reads %LOCALAPPDATA%\Skyrim\plugins.txt, Interface\Translations\<plugin>_<sLanguage>.txt via
  BSResourceNiBinaryStream (0x00AC6790/0x00AC6410/0x00AC69B0), adds to BSScaleformTranslator+0x14 tHashSet (GetCachedString 0x00A51800, CRC32_Calc4 0x00A4A570).
- le/game/ui.h: MenuManager (0x012E3548; menuTable +0xA4 lookup like SKSE tHashSet::Find), UIManager::AddMessage 0x00431B00, InputManager 0x012E7458
  (contexts +0x34, allowTextInput +0x98), INI settings (0x01B97F14 / 0x01B8FAF8, Get 0x005263E0), LookupFormByID 0x00451A30.
- Papyrus: Utility.GetINI*, Form.RegisterForModEvent/SendModEvent/RegisterForMenu/RegisterForKey (+Unregister*), Input.GetMappedKey/GetMappedControl, UI.* (19).
- skse.*: AllowTextInput, GetMappedKey, StartRemapMode, GetLastControl/Keycode, Log, Set/GetINISetting, Open/CloseMenu, ExtendData flags, SendModEvent, Store/LoadIndices.
  Still stubs: RequestActivePlayerEffects, ExtendForm, RequestActorValues, clipboard, GetPlayerSex, EnableMapMenuMouseWheel, ShowOnMap, GetModList.
- Result: all hooks PASS, EVENT_SINKS_INSTALLED=PASS, TRANSLATIONS_IMPORTED=PASS (0 files: vanilla plugins only), main menu reached. Natives not yet exercised (no SkyUI LE).

## Skyrim LE - stage L5: ExtendData hooks, equip natives, effects/map/mod list (2026-10-03)
- le/game/forms.h: fixed-offset readers for WEAP/ARMO/BOOK/SoulGem/Ammo/MagicItem/Spell/Potion/Enchantment/EffectSetting/Shout, extra data
  (BaseExtraList presence bits + GetType vtable walk, GetDisplayName via ExtraTextDisplayData::GenerateName 0x00428CA0), InventoryEntryData
  (GenerateName 0x00475AA0, GetValue 0x00475450, IsOwnedBy 0x00477010), ExtraContainerChanges, Actor (processManager +0x88 -> equippedObject +0x68,
  MagicTarget +0x54 slot 7), player 0x01B2E8E4 (GetDamage 0x00730810, GetArmorValue 0x007307E0), GetFormWeight 0x00457EC0, EquipManager 0x012E5FAC
  (EquipItem 0x006EF3E0, UnequipItem 0x006EE560), hand slots 0x0054C840/0x0054C810, MagicFavorites 0x01B2E39C, DataHandler mod list 0x012E2CB8+0x694.
- le/item_id.cpp: same CRC32 itemId as SE.
- le/scaleform/extend_data.cpp (all SKSE 1.7.3 sites, bytes verified against dumpbin before patching):
  StandardItemData ctor call 0x008433B0+0x49, MagicItemData ctor call 0x008742E0+0x49, favorites jmp 0x0085C580+0x96 / 0x0085C030+0x41 / 0x0085C2E0+0x64,
  enchant jmp 0x0084E450+0x9D (extra EnchantConstructMenu* arg), smithing/crafting/alchemy calls 0x00856C40+0x9D / 0x0084E130+0x9D / 0x0084E540+0xA0,
  alchemy category args jmp 0x0084F7A0+0x4F3, container categorization jmp 0x0084B4C0+0x45, map mouse wheel jmp 0x00899FD0+0x169.
- le/papyrus/equip_api.cpp: Form.GetName, Weapon.GetWeaponType, Armor.GetSlotMask, Spell.GetEquipType (RegisterForm(0x78,"EquipSlot") first),
  Actor.GetWornForm/GetEquippedObject/GetEquippedItemId/GetWornItemId/EquipItemEx/EquipItemById/UnequipItemEx, Game.IsObjectFavorited.
- skse.*: RequestActivePlayerEffects, ShowOnMap, GetModList, ForceContainerCategorization, EnableMapMenuMouseWheel now real.
- Result: EXTEND_DATA_HOOKS=PASS (all 12 sites), EQUIPSLOT_TYPE resolved=1, main menu reached. In-game behaviour untested (no SkyUI LE / save yet).
- Pitfalls: a member-function pointer to an incomplete class is not 4 bytes on MSVC (use the empty `Dummy` class); when verifying a hook site,
  compare only the known prefix, not the whole patched length.

## Skyrim LE - stage L6: scripts (.pex) built with the LE Papyrus compiler (2026-10-03)
- scripts/build_pex.ps1 run with `E:\work\work_skyrim\skyrimLE\Papyrus Compiler` and the LE `Data\Scripts\Source`: 13 .pex into build-le\Scripts
  (SKSE, UI, Input, StringUtil, EquipSlot, Form, Game, Utility, Math, Actor, Armor, Weapon, Spell), all added declarations verified present.
- Copied to the MO2 "Skyrim LE" instance as mod `Skyshim LE Scripts` (E:\work\work_skyrim\mod_le\mods\Skyshim LE Scripts\Scripts). Not yet enabled/tested.
- Docs: BUILD.md 9.1-9.3 (LE hook/log table, .pex build, open items), PROBLEMS.md/問題.md section 7 (problems 35-37), PROVENANCE.md LE rows.
- Remaining: L7 = SkyUI 5.1 (LE) in MO2 (user must supply), in-game verification of MCM/inventory/favorites/crafting/map/widgets on 1.9.32.

## Skyrim LE - stage L7: user confirms launch and operation in MO2 with SkyUI (2026-10-03)
- MO2 "Skyrim LE" (profile Default): mods `(system)SkyUI` (SkyUI.esp + SkyUI.bsa 1,476,360 bytes, supplied by the user), `0003(system)Alternate Start - Live Another Life`,
  `Skyshim LE Scripts` (13 .pex) enabled; executable build-le\skyshim_loader_le.exe, start in E:\work\work_skyrim\skyrimLE.
- User (in game): launch and operation confirmed on LE. The user did not list the individual menus, so no per-menu result is recorded here.
- skyshim.log of the user's last run (15:28): every hook PASS, EQUIPSLOT_TYPE resolved=1, EVENT_SINKS_INSTALLED=PASS, TRANSLATIONS Interface\Translations\SkyUI_JAPANESE.txt -> 241 entries,
  TRANSLATIONS_IMPORTED=PASS files=1 (plugins listed=10), SKSE_JS_INJECT=PASS x6. That log is from a run of about 10 s (main menu, then exit); the log is rewritten on every launch,
  so the run(s) in which the menus were used left no log.
- Found in that log: EXCEPTION code=C0000005 addr=0055E05F at exit (PROBLEMS.md problem 38). Reproduced locally without MO2/SkyUI: loader -> main menu -> WM_CLOSE -> same
  address and stack, exit code 0xC0000005 (2 of 2). Location: WinMain cleanup 0x0069E363 deletes TES (0x01B2E864) -> TES dtor 0x00437670 -> DataHandler cleanup 0x0043E910 ->
  loop at 0x0055FA32 deletes TESIdleForm objects -> TESIdleForm dtor 0x0055DF80 walks its children (+0x20): `mov [eax+24h],0` at 0x0055E05F with eax from 0x004885E0 (returns 0
  when the index is out of range) and no null check. Class names from RTTI (vtable slot 0 = 0x0055E300 -> TESIdleForm, 0x00438310 -> TES). No Skyshim frame except the WinMain wrapper.
  NOT yet determined whether it also happens without Skyshim (needs a run with the hooks off but the SM_REMOTESESSION answer and the crash logger kept).

## SE/AE - SKSE plugin host, first step (2026-10-03)
- New goal from the user: make these SKSE plugins work on SE first (LE later): Address Library, SSE Engine Fixes, Bug Fixes SSE, powerofthree's Tweaks, Scrambled Bugs,
  SSE Display Tweaks, Animation Queue Fix, Actor Limit Fix, Crash Logger. LE list for later: SKSE Plugin Preloader, Crash Fixes v12, Bug Fixes, Load Game CTD Fix,
  Animation Limit Crash Fix LE, Hyperion Suite V5 (user: "currently do not work"; the LE build has no plugin host).
- None of the nine target DLLs is on this PC (searched mod_*\mods, game folders, backups), so they are NOT verified yet. The user has to install them in MO2.
- src/plugins/plugin_host.{h,cpp} (CommonLib side) + plugin_win.{h,cpp} (Win32 only: directory scan, LoadLibrary, SEH-guarded Query/Load, near allocation).
  Flow as in SKSE's PluginManager: scan Data\SKSE\Plugins\*.dll (sorted), LoadLibrary, 1.5.97: SKSEPlugin_Query + SKSEPlugin_Load, AE: SKSEPlugin_Version check
  (address-library/signature independent or exact runtime in compatibleVersions) + SKSEPlugin_Load, then kPostLoad / kPostPostLoad. Runs in RuntimeInit right after
  Phase3Init (before WinMain, main thread). Reported SKSE version 2.0.20 (SE) / 2.2.6 (AE), release index 75; runtime packed as 0x01050610 for 1.5.97.
- Interfaces (layouts from CommonLib SKSE/Impl/Stubs.h): Scaleform (Register -> skse.plugins.<name> at injection; RegisterForInventory stored only), Papyrus (callbacks run
  after Skyshim's own registration), Task (main-thread pump), Messaging (RegisterListener/Dispatch like SKSE; GetEventDispatcher returns zeroed BSTEventSource storage,
  only ModCallbackEvent is sent), Trampoline (256 KB below the exe, 64 KB below skyshim.dll), Serialization (stub, no co-save), Object (zeroed storage).
- Messages: kInputLoaded and kDataLoaded are posted to the main-thread pump (InputLoaded when BSInputDeviceManager + PlayerControls exist, DataLoaded when the main menu is
  open); observed order: InputLoaded then DataLoaded, both at main-menu time. kPostLoadGame via a TESLoadGameEvent sink. Not sent: PreLoadGame, SaveGame, DeleteGame, NewGame.
- Switches: noplugins.txt in the Skyshim log folder or SKYSHIM_NO_PLUGINS (off), SKYSHIM_PLUGIN_DIR (extra folder, for tests without MO2).
- Local test (1.5.97, direct launch, SKYSHIM_PLUGIN_DIR with copies of plugins found on this PC): BackportedESLSupport.dll, hide_remote_desktop.dll, PapyrusUtil.dll,
  po3_ConsolePlusPlus.dll -> PLUGINS_LOADED=4 of 4, PLUGIN_PAPYRUS callbacks=1, main menu reached, window closed, exit code 0. Plugin logs show their own init and hooks.
- Bug found and fixed: AllocNear never found memory (VirtualQuery only reports upward from the queried page) -> PROBLEMS.md problem 39.
- AE (1.7.104): build passes; not run.
- Next: user installs the nine plugins in MO2 (SE) and runs; read skyshim.log (PLUGIN lines) and the plugin logs. Likely follow-ups: SKSE-timed kDataLoaded hook,
  save/load messages, co-save, Engine Fixes preloader (d3dx9_42.dll) interplay (PROBLEMS.md problem 17).

## LE - SKSE plugin host (2026-10-03)
- User asked for the LE plugin host as well. le/plugins/plugin_host.{h,cpp}: same flow as SKSE 1.7.3's PluginManager (scan Data\SKSE\Plugins\*.dll sorted, LoadLibrary,
  SKSEPlugin_Query + SKSEPlugin_Load with SEH guards, then kPostLoad / kPostPostLoad). Called from engine::Init after all Skyshim hooks. Reports SKSE 0x01070030,
  runtime 0x09200000, release index 48. Interfaces as in SKSE 1.7.3 PluginAPI.h: Scaleform (Register -> skse.plugins.<name>; RegisterForInventory stored only),
  Papyrus (callbacks run after Skyshim's own registration), Serialization (stub, no co-save), Task (main-thread pump), Messaging (RegisterListener / Dispatch /
  GetEventDispatcher: five zeroed 0x30-byte EventDispatcher blocks, only ModCallbackEvent is sent, through SendEvent_Internal 0x006EBC10).
- Messages are sent at SKSE's own sites (installed before the plugins load, only when at least one DLL exists): kDataLoaded after DataHandler::LoadScripts
  (0x00699100+0x280 -> 0x0043D100), kSaveGame before 0x00679200 (0x006814D0+0x1E2), kPreLoadGame / kPostLoadGame around 0x0067B720 (0x006821C0+0xB5),
  kNewGame after 0x00575A20 (0x00876710+0x57), kDeleteGame before 0x00680350 (0x00677600+0x10 and 0x00677890+0x73), kInputLoaded from the existing PlayerControls
  ctor hook (0x0069C82F). All six new sites verify (E8 + expected target) and log PASS.
- tests/le_plugin/test_plugin.cpp -> build-le\test_plugins\skyshim_le_test_plugin.dll (minimal SKSE plugin, PluginAPI structs only, logs every callback).
  Local run with SKYSHIM_PLUGIN_DIR=build-le\test_plugins: PLUGINS_LOADED=1 of 1; plugin log shows QUERY (skse=01070030 runtime=09200000 release=48), LOAD with all five
  interfaces, MESSAGE type 0, 1, 6 (main thread), 8 (data-loading thread), PAPYRUS registry, SCALEFORM view x3, TASK Run on the main thread + Dispose.
  Save / load / new game / delete messages: hooks installed, not exercised in game yet.
- The LE preloader in the game folder (d3dx9_42.dll, 240,128 bytes) looks for "<name>_preload" markers in Data\SKSE\Plugins and LoadLibrary's those DLLs early
  (strings in the DLL); it does not need SKSE. The six LE target plugins (Crash Fixes v12, Bug Fixes, Load Game CTD Fix, Animation Limit Crash Fix LE, Hyperion Suite V5)
  are not on this PC -> NOT verified. Exit-time exception (problem 38) is unchanged.

## SE/AE - plugin sources, po3 Tweaks built and loaded, SKSE-timed messages (2026-10-03, late)
- User: the sources of the SE target plugins are in E:\work\work_skyrim\src (EngineFixesSkyrim64 7.0.20, skse\po3-Tweaks 1.15.1, SKSE64Plugins = Bug Fixes SSE /
  Actor Limit Fix / Scrambled Bugs, SSEDisplayTweaks, CrashLoggerSSE 1.25.0, and skse\skse64 = SKSE64 2.2.6 source for 1.6.1170). No Animation Queue Fix source.
- What the sources need from SKSE (BUILD.md 10.5): Engine Fixes requires its `Initialize` export to be called by the Part 2 preloader (d3dx9_42.dll) before
  Query/Load, otherwise it shows a message box and terminates the process; po3 Tweaks: trampoline 450 bytes, Papyrus, PostLoad/PostPostLoad/DataLoaded; KernalsEgg
  plugins: SKSEPlugin_Load + (AE config only) SKSEPlugin_Version, no SKSEPlugin_Query -> this source is AE-only; Scrambled Bugs also uses Serialization;
  Display Tweaks: InputLoaded, PostPostLoad, DataLoaded, NewGame, PreLoadGame, PostLoadGame; Crash Logger: Papyrus + messaging.
- Built po3_Tweaks.dll (SE config) outside the repo with Ninja + the user's vcpkg (needed /DUNICODE /D_UNICODE and a 14.44 link environment, see BUILD.md 10.5).
  Loaded by Skyshim on 1.5.97: status=loaded, branch pool used, plugin log shows POST LOAD PATCH (16 fixes installed), compatibility check, POST POST LOAD PATCH,
  Papyrus function registered, DATA LOADED PATCH; main menu reached, exit code 0. In-game behaviour not checked.
- Message hooks at SKSE64's own sites (BUILD.md 10.6): pairs of (caller function ID, callee function ID), the call is located at run time. SE + AE: InputLoaded
  (35546/36545 -> PlayerControls ctor 41257/42336), DataLoaded (35554/36553 -> 13657/13766), NewGame (51246/52118 -> 24481/25003). AE only: SaveGame (35727 -> 35599),
  PreLoadGame/PostLoadGame (442580 -> 35600), DeleteGame (35533, 35535 -> 35726); save names are passed as empty strings (offset 0xBB0 not verified on 1.7.104).
  AE IDs come from SKSE64 2.2.6 addresses + versionlib-1-6-1170; all exist in versionlib-1-7-104 and the call offsets match (checked in the disassembly, not run).
  1.5.97 run: PLUGIN_INPUT_LOADED_HOOK / DATA_LOADED_HOOK / NEW_GAME_HOOK = PASS (+0xD4B, +0x3E8, +0x59); order PostLoad, PostPostLoad, InputLoaded, DataLoaded,
  all before the main menu. SE still lacks SaveGame / PreLoadGame / DeleteGame sites (PostLoadGame comes from TESLoadGameEvent).
- Not done: co-save (Serialization), Engine Fixes / Crash Logger / KernalsEgg / Display Tweaks builds (submodules or helper repos are not checked out), AE run.

## SE/AE - built-in preload; Engine Fixes 7.0.20 runs without d3dx9_42.dll (2026-10-04)
- User pointed out that the Engine Fixes 7.0.20 mod archive contains no d3dx9_42.dll. Correct: the main file (Downloads\Engine Fixes - Main File-17230-7-0-20-*.7z)
  holds AE\ and SE\ EngineFixes.dll (+pdb) and Required\ EngineFixes.toml, EngineFixes_preload.txt (empty marker), EngineFixes_SNCT.ini. d3dx9_42.dll is the separate
  "Part 2" download (preloader, extracted next to SkyrimSE.exe); it is not on this PC for SE. My earlier note "Part 2 must be installed" came from the message text in main.cpp.
- Skyshim now does the preloader's job itself (src/runtime.cpp PreloadPlugins): IAT hook on the exe's `_initterm_e` (api-ms-win-crt-runtime-l1-1-0.dll), first call ->
  for each `<name>_preload.txt` in Data\SKSE\Plugins (+ SKYSHIM_PLUGIN_DIR) LoadLibrary `<name>.dll` and call its `Initialize` export (SEH-guarded). Skipped when a
  d3dx9_42.dll from the game folder is loaded (so Initialize is never called twice). The noplugins switch also disables it. SkyrimSE.exe imports _initterm_e (checked).
- tests/se_plugin/test_plugin.cpp -> build-se|build-ae\test_plugins\skyshim_test_plugin.dll + skyshim_test_plugin_preload.txt (Initialize, Query, Version data, Load).
  1.5.97: INITIALIZE first, QUERY/LOAD preloaded=1, all 7 interfaces, both trampoline pools, messages 0/1/6/8, TASK Run on the main thread (only after the main menu
  has been up for a few seconds: the Main::Update pump starts late; 8 s was not enough in one run, 15 s was).
- Engine Fixes 7.0.20 SE DLL from the user's archive (copied to a scratch folder, SKYSHIM_PLUGIN_DIR): PLUGIN_PRELOAD ... Initialize called; EngineFixes.log shows PreLoad,
  TBB allocator, memory manager / scrapheap / scaleform allocator / havok memory patches, about 50 patches and fixes, "EngineFixes SKSE Load", the three DataLoaded fixes,
  "time to main menu 7165"; main menu for 12 s, window closed, exit code 0, no EXCEPTION. In-game behaviour not checked. This also covers PROBLEMS.md problem 17.
- AE (1.7.104): builds; not run.

## SKSE64Plugins: which revision is the SE one (2026-10-04)
- User asked whether the checked-out branch/tag of Bug Fixes SSE / Actor Limit Fix / Scrambled Bugs is simply not the SE one. Checked: the repository has only `main`
  (9060187, 2024-09-22) and no tags. For these three plugins SKSEPlugin_Query was dropped in b559a6c (2022-03-27 "SKSE64Plugins Anniversary Edition"); the last
  revision with the SE entry point is 1183d0b (2022-03-10): Scrambled Bugs 17, Bug Fixes SSE 6, Actor Limit Fix 5 (Query checks runtime >= 1.5.39; uses Messaging,
  Task and, for Scrambled Bugs, Serialization; v142, vcpkg x64-windows-static-md, fmt 8.1.1 + nlohmann-json 3.10.5). Ten other plugins on `main` still have a
  Query for the non-AE configuration, so my earlier wording "this source is AE-only" was right only for these three on `main`.
- Exported 1183d0b with `git archive` into a scratch folder (the user's checkout is untouched). Not built yet.

## SE/AE - co-save, all SKSE messages on 1.5.97, six target plugins run in game (2026-10-04)
- User: "go ahead" (dependency downloads allowed). Built outside the user's checkouts unless the project forbids it:
  SKSE64Plugins 1183d0b (git archive) -> ActorLimitFix.dll (v5), BugFixesSSE.dll (v6), ScrambledBugs.dll (v17) with msbuild + vcpkg manifest (fmt 8.1.1, nlohmann-json
  3.10.5), needs _CL_=/WX- /DFMT_CONSTEVAL= on 14.44; CrashLoggerSSE 1.25.0 -> build\release-msvc\CrashLogger.dll inside the user's repo (the project requires an
  in-tree build folder; submodule extern/CommonLibSSE-NG was fetched). SSE Display Tweaks cannot be built: its helper repository
  github.com/SlavicPotato/sse-build-resources answers "Repository not found". Batch files with UTF-8 Japanese comments broke cmd.exe parsing (ASCII only now).
- 1.5.97 hook sites for save / load / delete found by aligning call sequences of Save_Impl in 1.7.104 and 1.5.97 (BUILD.md 10.6): save body 34676 called from
  34818+0x18B and 34823+0x138, load body 34677 called from 34872+0x26C, delete 34817 called from 34613+0x77 and 34615+0x17. The save name is at params+0xBB0 on all
  three versions (verified at run time on 1.5.97). The load body takes 5 args on 1.5.97/1.6.1170 and 6 on 1.7.104, so the hook forwards 6
  (the earlier AE hook forwarded 5: fixed before any AE run).
- src/plugins/serialization.{h,cpp}: SKSE64-compatible co-save (.skse next to the .ess; header 'SKSE' v1; core section uid 0 with 'PLGN'; reads 'MODS'/'LMOD'/'LIMD';
  ResolveFormId/ResolveHandle; revert before load and new game; delete with the save). Written right after the game's save body returns, read right after a successful
  load body, before kPostLoadGame. No .skse is created when no plugin registered save/load callbacks. SetFormDeleteCallback is accepted but never called.
- src/engine.cpp SelfTest (only with env SKYSHIM_SELFTEST): main menu -> `coc Riverwood` -> Save("SkyshimSelfTest") -> Load -> "SELFTEST done".
- 1.5.97 results: all 8 message hooks PASS. Test plugin: SaveGame name "SkyshimSelfTest", .skse 184 bytes (2 sections), on load PreLoadGame name
  "SkyshimSelfTest.ess", revert, both records read back, ResolveFormId ok, PostLoadGame. Six target plugins together (Engine Fixes 7.0.20, po3 Tweaks 1.15.1,
  Bug Fixes SSE 6, Actor Limit Fix 5, Scrambled Bugs 17, Crash Logger 1.25.0): PLUGINS_LOADED=6 of 6, game start + save + load, no EXCEPTION, exit code 0,
  ScrambledBugs.log shows Saving/Saved and Loading/Loaded. Test saves and the ini files the plugins created in the game folder were removed afterwards.
- Not verified: MO2 launch, longer play, whether each fix takes effect, 1.7.104 (build only), SSE Display Tweaks, Animation Queue Fix, LE targets.

## AE 1.7.104 - plugin host verified with the test plugin (2026-10-04)
- build-ae\skyshim_loader.exe "H:\game\steam\steamapps\common\Skyrim Special Edition" + SKYSHIM_PLUGIN_DIR=build-ae\test_plugins + SKYSHIM_SELFTEST.
  First attempt: Steam was not running -> the game exited after 2 s with exit code 0x35 and started Steam (left running). Second attempt: the game ran but nothing was
  saved after `coc` (cause unknown, Steam had just started). Third attempt (after adding the "SELFTEST state" line): full pass.
- Result: preload (Initialize called), RUNTIME_VERSION=1.7.104.0, loader path SKSEPlugin_Version + SKSEPlugin_Load, all 7 message hooks PASS at +0xD7A, +0x3F7, +0x59,
  +0x2B3, +0x34F, +0x77, +0x17, messages 0/1/6/8, task on the main thread, SELFTEST state mainMenu=0 player=1 cell=00009732, PLUGIN_SAVE name=SkyshimSelfTest,
  co-save written (2 sections, 2,426 bytes), PLUGIN_LOAD name=SkyshimSelfTest.ess, records read back, ResolveFormId ok, kPostLoadGame, exit code 0.
  So the name offset 0xBB0 and the 6-argument load body hold on 1.7.104. Target plugins were not tried on 1.7.104.

## User run through MO2 (SE 1.5.97, skyrimSECK) with distributed plugins (2026-10-05)
- Mods enabled: SkyUI 5.2 SE, Address Library All in One, EngineFixes 7.0.20, CrashLogger 1.25.0 (+ msdia140.dll), SSE Display Tweaks 0.5.25 (2026-08-30 build),
  Bug Fixes SSE 6 (2022-03-09 binary). Executable = build-se\skyshim_loader.exe.
- skyshim.log: preload (EngineFixes Initialize called), PLUGIN_DIR dlls=5, all 8 message hooks PASS, PLUGINS_LOADED=4 of 5 (msdia140.dll "not an SKSE plugin"),
  both trampoline pools used (Display Tweaks), messages PostLoad/PostPostLoad/InputLoaded/DataLoaded to 3 listeners, SkyUI translations + injection,
  PLUGIN_LOAD Autosave1_..., PreLoadGame, no co-save for that save (no plugin registered serialization -> none written earlier, as designed), PostLoadGame,
  SkyUI widgets loading. No EXCEPTION, no Crash Logger crash log, no WER event. An autosave written at 07:33 shows the user had played in an earlier launch.
- Plugin logs: EngineFixes full patch list + DataLoaded fixes ("time to main menu 20608"), SSEDisplayTweaks "8 driver(s) initialized", present hook, framerate
  limiter, CrashLogger "installed crash handlers", BugFixesSSE "Initialized".
- SSE Display Tweaks is therefore verified with the user's binary (source cannot be built: helper repo missing). Remaining SE target: Animation Queue Fix (no DLL).

## Can the four plugins be merged into Skyshim? (2026-10-05, BUILD.md 10.9)
- User asked whether Engine Fixes, Crash Logger, Display Tweaks and Bug Fixes SSE could be integrated into Skyshim from source.
- Engine Fixes: MIT, ~4.7k lines, po3 CommonLibSSE fork (REX::TOML), tbb/safetyhook/xbyak/boost-regex/toml11 -> possible but days of porting for no functional gain.
  Crash Logger: GPL-3.0-or-later (COPYING) -> merging would make Skyshim GPL; heavy deps. Display Tweaks: MIT but depends on sse-build-resources (repo gone) and the
  SKSE64 SDK headers -> not possible. Bug Fixes SSE: no license in the repo -> cannot copy; only a clean re-implementation of its 3 fixes would be possible.
- Recommendation recorded: keep them as separately loaded DLLs (the host + preload already cover their needs); "bundle" or "build together" if one package is wanted.

## Distribution package (2026-10-05)
- User decided: ship the plugins as separate DLLs together with Skyshim (not merged, BUILD.md 10.9). scripts\make_package.ps1 builds
  dist\Skyshim-SE-1.5.97-<date>\ (+zip): Skyshim\ (loader, dll), Data\Scripts\ (13 .pex from build-se\Scripts, built with the SE Papyrus compiler),
  Data\SKSE\Plugins\ (Engine Fixes 7.0.20 x4 files, CrashLogger.dll + msdia140.dll 1.25.0, SSEDisplayTweaks.dll + ini 0.5.25; copied from the user's MO2 mod folders),
  licenses\ (EngineFixes MIT, CrashLogger GPL-3.0 COPYING + NOTICE with tag v1.25.0 / commit f039ed1 and a source offer, Display Tweaks MIT, CommonLibSSE-NG MIT),
  README.txt (contents, licenses, not included: Address Library / SkyUI / Bug Fixes SSE / EF Part 2, MO2 install, logs). Skyshim's own license is still undecided
  (no LICENSE in the repo; README says so). dist\ is gitignored. build_pex.ps1 -Out now resolves relative paths before changing directory.
- Verified: the packaged loader/dll/plugins (+ test plugin) pass the self-test on 1.5.97 (4 of 5 loaded, start/save/load, exit 0); also EF+DT, EF+CL and DT alone.
  One earlier package run did not get past `coc` (no SELFTEST state line); not reproduced in 4 later runs. Same flakiness as the first AE attempt; cause unknown.
- Display Tweaks hooks inside the same function as Skyshim's main-thread pump (ID 35565, at +0x5E3 and +0x366 vs our +0x748); no conflict observed.

## Native crash log (2026-10-05)
- User asked for Crash Logger 1.25.0-equivalent functionality inside Skyshim instead of bundling the GPL DLL. Added src\crash\crash_log.cpp
  (Win32 + dbghelp + DXGI only, clean-room; only the "re-assert the top-level filter from the VEH" technique was checked against a few lines of
  CrashLoggerSSE's CrashHandler.cpp) and engine.cpp describers (InstallCrashDescribers: TESForm -> FormID/type/name/EditorID/source file,
  TESObjectREFR base object, NiObjectNET name; esp/esm/esl list; SKSE plugin list via plugins::ForEachLoaded).
- Output: Documents\My Games\Skyrim Special Edition\Skyshim\crash-YYYY-MM-DD-HH-MM-SS.log (UTF-8 BOM): exception code/address (module+offset,
  symbol if a .pdb sits next to the DLL), access type/address, probable call stack (StackWalk64), registers and 128 stack qwords annotated
  (module+offset / RTTI class name via COL -> TypeDescriptor -> hierarchy, UnDecorateSymbolName("??_R0" + name + "@8") / string sample),
  OS/CPU/RAM/GPU, SKSE plugins, game plugins, module list with file versions.
- Mechanism: SetUnhandledExceptionFilter after LoadPlugins. The game replaces the filter after WinMain (1.5.97: SkyrimSE.exe+0x5B8E70; also on
  1.7.104), so the VEH in runtime.cpp re-asserts it on every exception and chains to whatever replaced it. The log is written only from the
  top-level filter: first-chance AVs can be handled (our own old `__try` stack scan was one - problem 40), so the VEH writes only for
  0xC0000409 / 0xC0000374 which bypass the filter. Fixed Readable() wraparound (register value -1 passed the check and faulted in the writer).
- Verified with SKYSHIM_SELFTEST=crash (deliberate write to 0x10 on the main thread 15 s after the main menu) on 1.5.97 and 1.7.104:
  CRASH_FILTER -> CRASH_LOG; the log has the stack, (Main*), (NiCamera*) name "WorldRoot Camera", (std::_Func_impl_no_alloc<...>*), esp and DLL
  lists. Normal self-test with the 6 target plugins (incl. Crash Logger) still passes; both re-assert the filter, Skyshim's filter chains on.
- make_package.ps1 no longer bundles Crash Logger by default (-WithCrashLogger restores it with COPYING + NOTICE); README documents
  crash-<date>.log. dist\Skyshim-SE-1.5.97-20261005 regenerated (EF + Display Tweaks only).
- Game symbols (2026-10-05): the user placed SkyrimSE.pdb (55 MB, Crash Logger-style PDB with the exe's Debug Directory GUID
  {813F85C0-21DB-4E71-B66E-5FD21D409629} age 1) in SKSE\Plugins. crash::AddSymbolDir adds <game>\Data\SKSE\Plugins and SKYSHIM_PLUGIN_DIR to the
  dbghelp search path (skyshim.log: CRASH_SYMBOL_DIR=... (SkyrimSE.pdb found|absent)); the module list in the crash log shows pdb=<path> for modules
  whose PDB loaded. Verified on 1.5.97: call stack shows Main::Update_1405B2FF0+0x74D -> Main::MainLoop+0x124 -> WinMain+0x35.

## Built-in SSE Engine Fixes (2026-10-05)
- User asked to build SSE Engine Fixes 7.0.20-equivalent functionality into Skyshim, using E:\work\work_skyrim\src\SE\EngineFixesSkyrim64 (MIT,
  commit ab19f32) as the source. Imported it into src\enginefixes\ (74 files copied verbatim, LICENSE included; PCH.h / settings / Version.h /
  entry points rewritten). SE 1.5.97 only: the AE-side offsets in the source are for 1.6.1170 and are unverified on 1.7.104, so the AE build
  does not contain it (ENGINE_FIXES=off (not built for this runtime)). Details: docs\BUILD.md 10.11, docs\PROVENANCE.md.
- The CommonLibSSE-NG snapshot already has the po3-style REL::Relocation helpers (write_call/write_branch/replace_func/write_vfunc/write_fill),
  so only five name differences needed fixing (unk0D8 -> volumetricShadowUtilityPasses, properties[0] -> alphaProperty, unk40 -> resourceStream,
  BSGraphics::Texture::unk20 -> raw 32-bit write at +0x20, BSRenderPass::unk20 -> shadowLightCount, handleEntryBits.underlying()).
  Replaced: REX::TOML -> own reader (same keys/defaults, Data\SKSE\Plugins\EngineFixes.toml + EngineFixesCustom.toml), SKSE task interface ->
  skyshim::mainthread::Post, boost::regex -> extension compare, SimpleIni -> small ini store. New vcpkg deps: xbyak, safetyhook (+zydis), tbb.
  CommonLib itself stays built without SKSE_SUPPORT_XBYAK; Trampoline::allocate(Xbyak::CodeGenerator&) is defined in enginefixes.cpp.
- Runtime: PreloadEngineFixes() runs from the _initterm_e hook before plugin preload (same point as EF's own preload). DataLoaded / PostLoadGame
  arrive through plugins::AddInternalListener (message hooks are installed even with zero plugins). When the built-in is active the external
  EngineFixes.dll is skipped in both preload and load; if d3dx9_42.dll + EngineFixes.dll are in the game folder the built-in stays off.
  Off switch: noenginefixes.txt in the log folder or SKYSHIM_NO_ENGINE_FIXES. Log: Skyshim\EngineFixes.log.
- Verified on 1.5.97 (self-test): install lines identical to the released EngineFixes.dll 7.0.20 log (57 lines), start/save/load, exit 0;
  with the 5 other target plugins (external EF skipped); settings file honoured (verbose, waterflow off, save size 64, regular quicksaves);
  off switch loads the external DLL; crash log still written and lists the built-in. AE 1.7.104 self-test still passes (one run ignored the
  save request once; rerun passed - noted as a second flake form in BUILD.md 11).
- Build note: the first full rebuild died with C1060 (compiler heap) because the machine had ~5 GB of commit left (no pagefile, many apps);
  `cmake --build <dir> -j 2` works (problem 41).
- Package: make_package.ps1 no longer bundles EngineFixes.dll; SE package ships EngineFixes.toml + EngineFixes_SNCT.ini (from the EF repo),
  EngineFixes LICENSE and the vcpkg copyright files of every statically linked library (fmt, spdlog, rsm-binary-io, xbyak, safetyhook, zydis,
  zycore, tbb). Only SSE Display Tweaks is still bundled as a DLL. dist regenerated and self-tested.
- Not verified: effect of each individual fix, long play sessions, launch from the user's MO2.

## Built-in Bug Fixes SSE 6 (2026-10-05)
- User reported that the author (KernalsEgg) gave permission to integrate Bug Fixes SSE 6 (the repo has no license). Ported the four fixes of
  the 1.5.97 source (KernalsEgg/SKSE64Plugins commit 1183d0b) into src\bugfixes\bugfixes.cpp, using CommonLibSSE-NG structs instead of the
  author's 67k-line Shared library (layouts verified equal). IDs, offsets, guard patterns and injected byte sequences are unchanged:
  magicEffectConditions (ActiveEffect::UpdateConditions ID 33287 replaced by an absolute jump to our reimplementation), movementSpeed
  (ID 36991+0xA8, 162-byte compare stub), speechExperience.enchantedItems / itemStacks (ID 50007+0xD1 / +0x1BE, GetValue ID 15757, 41-byte stubs).
  SE 1.5.97 only; AE build logs BUG_FIXES=off (not built for this runtime). Details: docs\BUILD.md 10.12, docs\PROVENANCE.md.
- Differences: settings file Data\SKSE\Plugins\BugFixesSSE.json is optional (absent -> all four on; original installs nothing without it);
  own comment-tolerant reader; log is one BUG_FIXES=... line in skyshim.log. Installed in RuntimeInit right before plugin loading; when active
  the external BugFixesSSE.dll is skipped. Off switch: nobugfixes.txt / SKYSHIM_NO_BUG_FIXES.
- Verified on 1.5.97: with SKYSHIM_DIAG=1 the new BUG_FIXES_DIAG lines (bytes read back from game memory) are identical for the built-in and
  for the released BugFixesSSE.dll 6 except the rel32 of the movement-speed call (stub lives elsewhere). Self-tests pass: built-ins only,
  with the 4 other target plugins (BugFixesSSE.dll / EngineFixes.dll skipped), and the regenerated package (Display Tweaks). Settings file
  honoured. Effects of the fixes themselves (needs gameplay) not verified.
- Self-test flake explained (problem 42): the game stops its main loop while its window is inactive, so posted tasks never ran and the test
  still printed "done". SelfTest now waits for each step (RunOnMain), logs foreground=0/1, and ends with "SELFTEST done INCOMPLETE" when a
  step did not run. The helper script also no longer matches lines from the previous run's log.
- One crash during these runs (problem 43, undetermined): background loader thread cloning a mesh (BSFadeNode::CreateClone -> NiTObjectArray,
  null read) with both built-ins + 4 plugins; two reruns passed. Free system commit was ~4 GB (no pagefile, other apps hold ~125 GB), so a
  failed allocation is suspected. The crash log now prints commit remaining/limit and the process's private bytes.
- Co-save fix (problem 44): overwriting a save when no plugin saves data now deletes a stale same-named .skse.
- AE 1.7.104 observations (not attributable to Skyshim changes): the save request was not carried out in 2 of 4 self-test runs (state line
  present, no PLUGIN_SAVE); one exit-time AV inside the game's own atexit destructors (face model release) after loading a save.
- Package: SE package now ships BugFixesSSE.json and credits the author; EngineFixes.dll / BugFixesSSE.dll are not bundled (built in).

## Engine Fixes and Bug Fixes in the AE build (1.7.104) (2026-10-05)
- User asked to put both into the AE build. Verified every Engine Fixes AE patch site against the unpacked 1.7.104 image
  (new diagnostic SKYSHIM_DUMP_IMAGE dumps the image from the running game; tools\ef_verify\*.py read the 1.6.1170 / 1.7.104 Address
  Libraries - 1.7.104 is "format 5": 96-byte header + uint32 table indexed by id - compare function extents, .pdata lengths, expected bytes,
  call targets). ~120 of 131 sites are valid as-is; 11 were re-derived for 1.7.104 (archery 44027+0x445, ambient specular 107300+0x1293,
  parallax 107300+0xB7F, calendar 40445+0x268, global time BookMenu 51049+0xC3E, shadow light 108496+0x1BFD, tree reflections id 527785,
  vertical look 33119/50770 +0x99, scaleform 82323+0x16C, waterflow shader return +0xF (upstream returns into the middle of an instruction)).
- Structure layouts: enabling everything crashed after a load in DoublePerkApply (PlayerCharacter::addedPerks: the game uses +0x4C0 on
  1.7.104, CommonLibSSE-NG's AE layout does not). So on 1.7.104 the 26 fixes that read CommonLib struct members are held back until each
  layout is verified (HoldBackUnverified in enginefixes.cpp; SKYSHIM_ENGINE_FIXES_UNVERIFIED lifts it for investigation). Installed on
  1.7.104: the 5 memory patches, the byte-patch / stub-only fixes, and 6 patches. BUILD.md 10.13, PROBLEMS 45.
- Bug Fixes SSE on 1.7.104: same 4 fixes with the author's AE ids/offsets (34062, 38019+0xA6, 50951, 15995); guard patterns all match and
  the game's own EvaluateConditions uses the same ActiveEffect offsets.
- Verified on 1.7.104: startup, 29 install lines, self-test in a small cell (SKYSHIM_SELFTEST_CELL=qasmoke) incl. save/co-save/load, exit 0
  (SafeExit removes the exit-time AV seen earlier). NOT verified: large cells - this PC had 3-4.5 GB of commit left; 1.7.104 commits 2.3 GB
  at the main menu and 2.8 GB in the small cell, Riverwood runs out (texture loads fail with out-of-memory, then AVs). Memory sampling in the
  test script showed lowest free commit 0 MB in the failing SE Riverwood + 4 plugins run too, which settles problem 43 as real exhaustion.
- Crash log now writes the memory lines first. Self-test destination cell is configurable. SE (1.5.97) and LE still build; SE self-test
  passes in the small cell after these changes.

## Crash Logger logs, wide-cell checks (2026-10-05 evening)
- User asked why Crash Logger's own logs were never available. Cause: skyshim.dll lived under a non-ASCII folder (独自SKSE); Crash
  Logger 1.25.0 aborts its report with "print_exception: bad conversion" (136 bytes). From an ASCII path it wrote a full 502-line
  report. skyshim.log now warns when skyshim.dll's path is non-ASCII; README tells users to use an ASCII path. skyshim.pdb is now
  produced (/Zi + /DEBUG) so both crash logs resolve Skyshim frames. Problem 46.
- Memory freed by the user (50-60 GB commit). 1.5.97 Riverwood with both built-ins + 6 external plugins incl. Animation Queue Fix
  1.0.2 (found in the user's MO2 mods; earlier notes saying "no DLL" were wrong): start/save/co-save/load/exit OK -> all 9 SE targets
  run together. Problem 43 concluded as memory exhaustion.
- 1.7.104 Riverwood crashed every time with the built-in Engine Fixes, in rendering (a BSTriShape called as a shader). Bisected to
  RenderPassCache (BSRenderPass layout); now held back on 1.7.104 too (27 held). After that, Riverwood start/save/load/exit passed twice.
  Problem 47. Crash self-test now falls back to the test thread when the main loop is paused.

## Review fixes (2026-10-06)
- P1: InitializeHitDataNullPtrCrash used SE id 44001 (upstream bug); correct is 42832 (+0xE = mov r15,r9; mov rbp,r8). Fixed, with a
  byte check before writing. All other SE sites re-verified against the 1.5.97 image (tools\ef_verify\ef_sites_se.py): no other mismatch.
- P1: a plugin returning false from SKSEPlugin_Load kept its registrations while its DLL was freed. Now registrations (listeners,
  Scaleform, Papyrus, co-save) are rolled back and the DLL stays loaded (SE/AE and LE). Verified on 1.5.97 with the test plugin
  (SKYSHIM_TEST_PLUGIN_FAIL_LOAD).
- P1: AE accepted pre-1.6.629-layout plugins. CheckVersionData now mirrors SKSE64 (unknown flags, StructsPost629/NoStructUse, version
  list, required SKSE). Verified on 1.7.104: the test plugin (now declaring StructsPost629) loads; a copy patched to the old flag is refused.
- Observed: 1.7.104 AV at SkyrimSE.exe+0x1012512 when the window is closed a few seconds after the main menu, independent of Engine Fixes.

## Second review fixes (2026-10-06)
- LE VMIdentifier Increment/DecrementLock now follow SKSE 1.7.3 (lock bit + AddRef on 1->2, lock bit + Release on 2->1). LE builds and
  starts to the main menu; the code path itself (SkyUI Papyrus calls) not exercised in game.
- SE/AE: Papyrus event registrations (mod events, menus, keys) are now cleared on load/new game, saved into the co-save core section
  ('SKMR'/'SKKR'/'SKME', own format; SKSE's 'MENR'/'KEYR'/'MCBR'/'CHRR' are also read since 2026-10-12, problem 65) and restored with handle resolution. Save/load hooks are installed
  even with no plugins. Verified: 1.5.97 (save, extra unsaved registration dropped on load, restored after a game restart) and 1.7.104
  Riverwood. LE: not done (no co-save).
- Loaders: injection waits 60 s and treats a timeout / STILL_ACTIVE as failure without freeing the remote buffer (SE/AE/LE).
- Noted, unmeasured: extend_data.cpp rescans whole lists on each update.

## Third review fixes (2026-10-06)
- Crash filter: thread-local re-entry guard so mutual chaining with another DLL's filter cannot recurse. Crash Logger still writes its log.
- SE/AE events: PersistHandle on new/restored registrations, ReleaseHandle on unregister/revert (as SKSE). Persistence test still passes.
- Papyrus: Substring treats len <= 0 as "to the end" (declaration default changed to 0 like SKSE, SE .pex rebuilt; LE .pex not rebuilt);
  RightShift is a logical (unsigned) shift, >= 32 or negative gives 0. SE/AE and LE.

## LE: built-in Plugin Preloader, Crash Fixes v12, Load Game CTD Fix (2026-10-06)
- le/preload.cpp, run from a GetCommandLineA IAT hook (CRT init, before static initializers; same point as the LE preloader d3dx9_42.dll):
  SKSE.ini [Memory] heap sizes (as SKSE 1.7.3 Hooks_Memory, values checked before writing), Crash Fixes pre-apply options,
  then LoadLibrary of every <name>.dll that has <name>_preload.txt (skipped when d3dx9_42.dll sits in the game folder).
- le/crashfixes: Crash Fixes v12 headers copied unchanged; crashfixes.cpp replaces main.cpp. Missing ini keys fall back to the
  shipped CrashFixPlugin.ini values. External CrashFixPlugin.dll is skipped while the built-in one is active (nocrashfixes.txt to stop).
- le/loadgamefix.cpp: PreLoadGame -> SetProcessAffinityMask(lowest core); Loading Menu close (or failed load) -> restore.
  Message hooks are now installed even without plugin DLLs. External LoadGameFix.dll skipped (noloadgamefix.txt to stop).
- Verified: direct start from skyrimLE to the main menu (SKSE_MEMORY=PASS 768MB, CRASH_FIXES_PRELOAD/CRASH_FIXES=PASS, LOAD_GAME_FIX=on),
  also with UseOSAllocators/OverwriteArrayAllocator/HighFrequencyOSTimer=1. Not verified: fix effects. Save load pin/restore verified 2026-10-07 (pinned 00000001, restored 0000FFFF after the Loading Menu closed).

## LE: built-in Bug Fixes v1 and Animation Loading Fix 1.1.0 (2026-10-06)
- le/bugfixes: Bug Fixes v1 headers copied unchanged (inside namespace skyshim_le_bugfixes_src to avoid clashing with Crash Fixes globals);
  own plugin_header.h (START_ASM/END_ASM, WriteJump, WriteMemory). Missing ini keys fall back to the shipped BugFixPlugin.ini
  (all on except CapHavokFPS=0). External BugFixPlugin.dll skipped (nobugfixes.txt to stop).
- le/animfix.cpp: rewrite of AnimationLoadingFix 1.1.0 (includes the animation limit fix): movsx->movzx at 0x00BE6CB7, QueuedPlayer vtable
  slot 0x13 and call at 0x00651232 (player animation load ordering). Values checked before writing. noanimfix.txt to stop.
- Verified: start to the main menu; BUG_FIXES=PASS (4 fixes), ANIM_FIX=PASS; patched bytes read back from the running process.

## LE: SkyUI NewGame crash fixed (2026-10-06, problem 57)
- Cause: le/game/scaleform.h declared only the array Invoke, so it was called as vtable slot 22, which is the variadic
  Invoke(name, result, fmt, ...) (0x00971E30, this on the stack). The array Invoke is slot 23 (0x00972F70). Every UI.Invoke* failed or crashed.
- Fix: declare InvokeFormat (22) and Invoke (23) explicitly. Papyrus NoWait flags now match SKSE 1.7.3 (NoWaitLikeSKSE in native.h).
  Added PROCESS_EXIT logging and isolation switches (noscaleforminject/notranslations/noextenddata/nouiinvoke.txt).
- Verified by the user in MO2 with SkyUI + Alternate Start and all built-in fixes: NewGame, widgets, MCM, save, item menus; 31 UI invokes succeeded.

## LE: co-save (.skse) implemented (2026-10-07)
- le/plugins/serialization.cpp: SKSESerializationInterface v4 (SKSE 1.7.3 layout), same file format as SKSE 1.7.3 ('MODS' list in uid 0 for
  ResolveFormId/ResolveHandle). Written/read right after the Papyrus VM save/load (0x008D3750+0x101 -> 0x008CD8F0, 0x008D69C0+0x1B9 -> 0x008D3DB0),
  revert after VM revert (0x008D6990+0x17, 0x008D6D00+0x116 -> 0x008D5DF0) and before NewGame; form delete hook 0x008D6550+0x2A -> 0x008D4C40.
  Save name is set by the existing SaveGame/LoadGame message hooks. Hooks are installed even without plugin DLLs.
- le/events: menu/key/mod-event registrations are saved as 'SKMR'/'SKKR'/'SKME' v1 (same as SE), reverted before load/new game, removed on form delete.
- tests/le_plugin writes 'TCNT'/'TFRM' records under uid 'SKTP' and logs COSAVE lines.
- Verified: build; direct launch shows all 5 hooks PASS and the test plugin registering callbacks. Not verified: in-game save/load (no LE self-test).

## LE: heap allocator choice like Hyperion Suite V5 (2026-10-07)
- le/crashfixes/heap_backend.cpp: CrashFixPlugin.ini [Patch] Allocator=0 crt (default) / 1 TBB scalable_malloc / 2 mimalloc, or SKYSHIM_ALLOCATOR.
  crashfixes.cpp macro-redirects malloc/free/realloc/_aligned_*/_strdup of the original sources; 1 or 2 also turns on UseOSAllocators.
- Deps: 32-bit static mimalloc 3.2.8 and tbbmalloc 2022.3.0 from vcpkg into build-le/deps (docs/BUILD.md 10.16).
- Verified: direct start to DataLoaded with each choice (HEAP_ALLOCATOR=mimalloc/tbb/crt), no exception. Not verified: in-game stability.

- 2026-10-07 in game (user, MO2): save created "<name>.skse" (EVENT_REGS_SAVED menus=9 keys=4 modevents=27, PLUGIN_COSAVE_SAVE=PASS); loading it restored the registrations
  (PLUGIN_COSAVE_LOAD=PASS sections=1, saved mods=10). A save made before co-save existed loads normally (PLUGIN_COSAVE_LOAD=none).

## SE/AE: built-in Animation Queue Fix equivalent (2026-10-07)
- src/animqueuefix (own code; the original is GPL-3.0 and is not copied). After the .hkx load request call at
  BSResource::EntryDB<BShkbHkxDB::DBTraits> vfunc 3 +0x2B (ID 62584/63517), take the AnimationFileManager singleton lock (+0x14)
  and call its UpdateQueue (ID 63080/63995). Sites checked in both 1.5.97 and 1.7.104 images. External AnimationQueueFix.dll is skipped.
- Verified: SKYSHIM_SELFTEST 1.5.97 Riverwood, 1.7.104 qasmoke and Riverwood (start, save, load, no exception); hook is called (first call logged).

## SE: built-in powerofthree's Tweaks 1.16.0 (2026-10-09)
- User asked to adapt E:\work\work_skyrim\src\po3-Tweaks to Skyshim. That repo became GPL-3.0 at c6e8ff6 (2026-08-24); the user chose the last MIT
  commit c53dc8a (1.16.0) and built-in integration. Sources copied to src/po3tweaks (MIT LICENSE kept); main.cpp replaced by po3tweaks.cpp.
- Own logger (po3_Tweaks.log; spdlog default logger belongs to Engine Fixes), own trampoline (re-creating SKSE::GetTrampoline would free EF's),
  plugins::AddInternalPapyrus for IsTweakInstalled/ScriptSpeedup, AddInternalListener for PostLoad/PostPostLoad/DataLoaded. External po3_Tweaks.dll skipped.
- GetFormEditorID is exported from skyshim.dll; a 2 KB forwarder po3_Tweaks.dll next to skyshim.dll keeps GetModuleHandle(L"po3_Tweaks") users working.
- Fixed: Xbyak 7.28 rejects call(qword[...]) -> ptr[...] (problem 60). SE 1.5.97 only. Off switch: nopo3tweaks.txt / SKYSHIM_NO_PO3_TWEAKS.
- Verified: self-test 1.5.97 Riverwood with the other target plugins: all default fixes "Installed", start/save/load, no exception. BUILD.md 10.20.

## SE: built-in Scrambled Bugs 17 (2026-10-09)
- User asked to integrate E:\work\work_skyrim\src\SKSE64Plugins\ScrambledBugs; no license in the repo, user says the author (KernalsEgg) gave permission.
  Base: 1.5.97 commit 1183d0b (v17). ScrambledBugs + the author's Shared library (~4.5k lines at that commit) copied verbatim into src/scrambledbugs and
  built as a static lib with namespace macros (SKSE/Skyrim/Relocation/Utility -> ScrambledBugsShared_*) to avoid clashing with CommonLib.
- New plugins::AddInternalPlugin: the original SKSEPlugin_Query/Load (renamed, not exported) run through Skyshim's SKSE interface before the DLLs,
  so plugin handle, co-save and trampoline work exactly like the DLL. External ScrambledBugs.dll skipped. Off: noscrambledbugs.txt / SKYSHIM_NO_SCRAMBLED_BUGS.
- Changes: plugin path -> <game>\Data\SKSE\Plugins\ScrambledBugs.dll (json location as original), log -> Skyshim folder, fmt::runtime for fmt 12.
- Verified: self-test 1.5.97 Riverwood: loaded as handle 1, settings from json, Saving/Saved + Loading/Loaded, no exception. BUILD.md 10.21.

## SE: built-in Actor Limit Fix 5 (2026-10-09)
- Same author/commit as Scrambled Bugs (1183d0b, permission per the user). Shared moved to src/kernalsegg_shared and built once per plugin
  (skyshim_add_kernalsegg_plugin in CMakeLists.txt) with its own namespace prefix (SKSE/Skyrim/Relocation/Utility/Math), because each original DLL
  has its own Shared singletons (plugin path, log, Trampoline, SKSE::Cache); a shared copy would make the second Trampoline::Commit redo the first's patches.
  Plugin file name and log-path function come in as KERNALSEGG_PLUGIN_FILE / KERNALSEGG_LOG_PATH_FN. Settings() made static in both plugins.
- Verified: self-test 1.5.97 Riverwood: ActorLimitFix handle 1 + ScrambledBugs handle 2 (built-in 2), separate logs with their json values,
  start/save/load, no exception. dumpbin: no unintended common symbols left. BUILD.md 10.22.

## SE: KernalsEgg plugins moved to skyshim_kernalsegg.dll (2026-10-09, problem 61)
- From MO2, the built-in Scrambled Bugs stopped with "AddressLibrary.cpp(116,31): Failed to open ...\Data\SKSE\Plugins\version-1-5-97-0.bin" and
  skyshim.log was never written: Addresses.h resolves IDs in namespace-scope inline variables (static init), which ran inside skyshim.dll's DllMain
  while the loader had the game suspended, before MO2's usvfs was in the process (Address Library only exists in the VFS).
- Fix: both static libs now link into skyshim_kernalsegg.dll (next to skyshim.dll, .def exports the 4 entry points); Register() LoadLibrary's it
  just before plugin loading, so static init happens at the same point as the original DLLs. Package script copies it.
- Verified from the user's MO2: ADDRESS_DB_FILE via VFS, both built-ins loaded, 7 MO2 plugins, DataLoaded, no exception.
