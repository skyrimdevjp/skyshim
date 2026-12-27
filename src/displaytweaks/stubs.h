#pragma once
// ゲームの命令の途中に入れる中継コード。SSE Display Tweaks 0.5.12(SlavicPotato、MIT。同じフォルダの LICENSE)の controls.cpp、havok.cpp、
// misc.cpp、papyrus.cpp の JITASM の部分を移植したもの(1.5.97 用だけ)。0.5.25 の DLL が 1.5.97 で作る命令とも、同じになることを確かめた。
// ゲームにも CommonLib にも依存しない(tests/displaytweaks_test.cpp で、実際に動かして確かめる)。
// a_return は、終わった後に戻る場所。float へのポインターは、使うたびに読む(ゲームの中で設定が替わっても従う)。
#include <cstddef>
#include <cstdint>

namespace skyshim::displaytweaks::stubs
{
	struct Code
	{
		std::uint8_t bytes[160]{};
		std::size_t  size{ 0 };
	};

	// xmm0 *= xmm2 * 60 * 時間 * 倍率、ret。
	Code PhysicsDamage(const float* a_time, float a_mult);
	// xmm9 = しきい値、[rsp+30h] = FLT_MAX(元の命令)。
	Code MovementThreshold(std::uintptr_t a_return, float a_threshold);
	// a_function(rax = PlayerControls, rbx = FirstPersonState)。
	Code SittingLook(std::uintptr_t a_return, const void* a_function);
	// xmm1(a_vertical なら xmm2)= **a_speed * 60 * a_mult * 時間。
	Code MapMove(std::uintptr_t a_return, const float* const* a_speed, const float* a_time, float a_mult, bool a_vertical);
	// xmm0 -= **a_increment * 60 * 時間。
	Code VanityCamera(std::uintptr_t a_return, const float* const* a_increment, const float* a_time);
	// xmm1 = **a_speed * 60 * 時間。
	Code DialogueLook(std::uintptr_t a_return, const float* const* a_speed, const float* a_time);
	// [rbx+2Ch] = xmm0(元の命令)、a_function(rbx = PlayerControls)。
	Code DialogueEdge(std::uintptr_t a_return, const void* a_function);
	// xmm4 *= [rcx+1Ch](元の命令)* 60 * 時間。
	Code GamepadCursor(std::uintptr_t a_return, const float* a_time);
	// xmm1 *= 0.016667(元は、フレームの時間を掛ける)。
	Code Lockpick(std::uintptr_t a_return);
	// xmm0 *= xmm1(元の命令)、xmm2 *= 0.0571429(元は、フレームの時間を掛ける)。
	Code FreeCameraVertical(std::uintptr_t a_return);
	// xmm10 = [rax+24h](元の命令)、xmm8 *= 20 * xmm1。
	Code FreeCameraForward(std::uintptr_t a_return);
	// xmm3 = xmm0(元の命令)、走っている(ZF = 0)なら *= **a_runSpeed、*= 20 * 時間。
	Code FreeCameraUp(std::uintptr_t a_return, const float* const* a_runSpeed, const float* a_time);
	// a_function(r14)。
	Code LoadIni(std::uintptr_t a_return, const void* a_function);
	// a_filter(r14) が false なら a_skip へ。true なら a_original(rbp)(元の命令)の後に a_return へ。
	Code LoadScreen(std::uintptr_t a_return, std::uintptr_t a_skip, const void* a_filter, std::uintptr_t a_original);
	// xmm6 = a_function()。
	Code UpdateBudget(std::uintptr_t a_return, const void* a_function);
}
