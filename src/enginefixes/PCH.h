#pragma once
// SSE Engine Fixes 7.0.20(aers、MIT。src/enginefixes/LICENSE)を Skyshim に取り込んだもの。このファイルは、元の src/PCH.h に当たる。
// 元との違い: 設定の読み取り(REX::TOML)と版の情報(Version.h)は、このフォルダの自前のものを使う。ゲームの版は 1.5.97 だけ。

#include <string_view>

#include <RE/Skyrim.h>
#include <REX/W32/OLE32.h>
#include <REX/W32/SHELL32.h>
#include <SKSE/SKSE.h>

#define WIN32_LEAN_AND_MEAN

#define NOGDICAPMASKS
#define NOVIRTUALKEYCODES
// define NOWINMESSAGES
#define NOWINSTYLES
#define NOSYSMETRICS
#define NOMENUS
#define NOICONS
#define NOKEYSTATES
#define NOSYSCOMMANDS
#define NORASTEROPS
#define NOSHOWWINDOW
#define OEMRESOURCE
#define NOATOM
#define NOCLIPBOARD
#define NOCOLOR
// #define NOCTLMGR
#define NODRAWTEXT
#define NOGDI
#define NOKERNEL
// #define NOUSER
// #define NONLS
// #define NOMB
#define NOMEMMGR
#define NOMETAFILE
#define NOMINMAX
// #define NOMSG
#define NOOPENFILE
#define NOSCROLL
#define NOSERVICE
#define NOSOUND
#define NOTEXTMETRIC
#define NOWH
#define NOWINOFFSETS
#define NOCOMM
#define NOKANJI
#define NOHELP
#define NOPROFILER
#define NODEFERWINDOWPOS
#define NOMCX

#include "windows.h"

#include <ShlObj.h>

#include <safetyhook.hpp>
#include <tbb/concurrent_hash_map.h>
#include <xbyak/xbyak.h>

namespace logger = SKSE::log;

using namespace std::literals;

#include "settings.h"

#include "Version.h"

// 元は SKYRIM_AE の有無で 1.5.97 用と 1.6.1170 用を切り替える。Skyshim の AE 用のビルドの対象は 1.7.104 なので、
// AE 側の ID とオフセットは、1.7.104 の実行ファイルで 1 か所ずつ確かめ、違っていた所は 1.7.104 用に直してある
// (「Skyshim: AE 側は 1.7.104 用」の注記。確かめ方は docs/BUILD.md の 10.13、道具は tools/ef_verify)。
#if defined(SKYRIM_SUPPORT_AE) && !defined(SKYRIM_AE)
#    define SKYRIM_AE
#endif

#ifdef SKYRIM_AE
#    define VAR_NUM(se, ae) ae
#else
#    define VAR_NUM(se, ae) se
#endif
