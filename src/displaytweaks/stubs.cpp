#include "stubs.h"

#include <xbyak/xbyak.h>

namespace skyshim::displaytweaks::stubs
{
	namespace
	{
		constexpr float k60 = 60.0f, k20 = 20.0f;

		// 命令を作る。定数は、コードの後ろに 8 バイトか 4 バイトの値で置く(どこへ写しても動く)。
		struct Builder : private Code, Xbyak::CodeGenerator
		{
			Builder() : CodeGenerator(sizeof(bytes), bytes) {}

			// [rip+x] で読む値。
			const Xbyak::RegRip At(const Xbyak::Label& a_label) { return rip + a_label; }

			void Value(Xbyak::Label& a_label, std::uint64_t a_value) { L(a_label); dq(a_value); }
			void Value(Xbyak::Label& a_label, const void* a_value) { Value(a_label, reinterpret_cast<std::uintptr_t>(a_value)); }
			void Value(Xbyak::Label& a_label, float a_value) { L(a_label); db(reinterpret_cast<const std::uint8_t*>(&a_value), sizeof(a_value)); }

			// a_xmm = **a_pointer
			void LoadSetting(const Xbyak::Xmm& a_xmm, const Xbyak::Label& a_pointer)
			{
				mov(rcx, ptr[At(a_pointer)]);
				mov(rcx, ptr[rcx]);
				movss(a_xmm, dword[rcx]);
			}

			Code Finish()
			{
				size = getSize();
				return *this;
			}
		};
	}

	Code PhysicsDamage(const float* a_time, float a_mult)
	{
		Builder      b;
		Xbyak::Label time, sixty, mult;
		b.mulss(b.xmm0, b.xmm2);
		b.movss(b.xmm1, b.dword[b.At(sixty)]);
		b.mov(b.rcx, b.ptr[b.At(time)]);
		b.mulss(b.xmm1, b.dword[b.rcx]);
		b.mulss(b.xmm0, b.xmm1);
		b.mulss(b.xmm0, b.dword[b.At(mult)]);
		b.ret();
		b.Value(time, a_time);
		b.Value(sixty, k60);
		b.Value(mult, a_mult);
		return b.Finish();
	}

	Code MovementThreshold(std::uintptr_t a_return, float a_threshold)
	{
		Builder      b;
		Xbyak::Label back, threshold;
		b.movss(b.xmm9, b.dword[b.At(threshold)]);
		b.mov(b.dword[b.rsp + 0x30], 0x7F7FFFFF);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(threshold, a_threshold);
		return b.Finish();
	}

	Code SittingLook(std::uintptr_t a_return, const void* a_function)
	{
		Builder      b;
		Xbyak::Label back, function;
		b.mov(b.rcx, b.rax);
		b.mov(b.rdx, b.rbx);
		b.call(b.ptr[b.At(function)]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(function, a_function);
		return b.Finish();
	}

	Code MapMove(std::uintptr_t a_return, const float* const* a_speed, const float* a_time, float a_mult, bool a_vertical)
	{
		Builder      b;
		Xbyak::Label back, speed, time, sixty, mult;
		const auto&  out = a_vertical ? b.xmm2 : b.xmm1;
		b.LoadSetting(b.xmm3, speed);
		b.mulss(b.xmm3, b.dword[b.At(sixty)]);
		b.mulss(b.xmm3, b.dword[b.At(mult)]);
		b.mov(b.rcx, b.ptr[b.At(time)]);
		b.movss(out, b.dword[b.rcx]);
		b.mulss(out, b.xmm3);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(time, a_time);
		b.Value(speed, a_speed);
		b.Value(mult, a_mult);
		b.Value(sixty, k60);
		return b.Finish();
	}

	Code VanityCamera(std::uintptr_t a_return, const float* const* a_increment, const float* a_time)
	{
		Builder      b;
		Xbyak::Label back, increment, time, sixty;
		b.LoadSetting(b.xmm1, increment);
		b.mulss(b.xmm1, b.dword[b.At(sixty)]);
		b.mov(b.rcx, b.ptr[b.At(time)]);
		b.mulss(b.xmm1, b.dword[b.rcx]);
		b.subss(b.xmm0, b.xmm1);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(time, a_time);
		b.Value(sixty, k60);
		b.Value(increment, a_increment);
		return b.Finish();
	}

	Code DialogueLook(std::uintptr_t a_return, const float* const* a_speed, const float* a_time)
	{
		Builder      b;
		Xbyak::Label back, speed, time, sixty;
		b.LoadSetting(b.xmm1, speed);
		b.mulss(b.xmm1, b.dword[b.At(sixty)]);
		b.mov(b.rcx, b.ptr[b.At(time)]);
		b.mulss(b.xmm1, b.dword[b.rcx]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(time, a_time);
		b.Value(sixty, k60);
		b.Value(speed, a_speed);
		return b.Finish();
	}

	Code DialogueEdge(std::uintptr_t a_return, const void* a_function)
	{
		Builder      b;
		Xbyak::Label back, function;
		b.movss(b.dword[b.rbx + 0x2C], b.xmm0);
		b.mov(b.rcx, b.rbx);
		b.call(b.ptr[b.At(function)]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(function, a_function);
		return b.Finish();
	}

	Code GamepadCursor(std::uintptr_t a_return, const float* a_time)
	{
		Builder      b;
		Xbyak::Label back, time, sixty;
		b.mulss(b.xmm4, b.dword[b.rcx + 0x1C]);
		b.mulss(b.xmm4, b.dword[b.At(sixty)]);
		b.mov(b.rax, b.ptr[b.At(time)]);
		b.mulss(b.xmm4, b.dword[b.rax]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(time, a_time);
		b.Value(sixty, k60);
		return b.Finish();
	}

	Code Lockpick(std::uintptr_t a_return)
	{
		Builder      b;
		Xbyak::Label back, scale;
		b.mulss(b.xmm1, b.dword[b.At(scale)]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(scale, 0.016667f);
		return b.Finish();
	}

	Code FreeCameraVertical(std::uintptr_t a_return)
	{
		Builder      b;
		Xbyak::Label back, scale;
		b.mulss(b.xmm0, b.xmm1);
		b.mulss(b.xmm2, b.dword[b.At(scale)]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(scale, 1.0f / 17.5f);
		return b.Finish();
	}

	Code FreeCameraForward(std::uintptr_t a_return)
	{
		Builder      b;
		Xbyak::Label back, twenty;
		b.movss(b.xmm10, b.dword[b.rax + 0x24]);
		b.mulss(b.xmm8, b.dword[b.At(twenty)]);
		b.mulss(b.xmm8, b.xmm1);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(twenty, k20);
		return b.Finish();
	}

	Code FreeCameraUp(std::uintptr_t a_return, const float* const* a_runSpeed, const float* a_time)
	{
		Builder      b;
		Xbyak::Label back, runSpeed, time, twenty, walking;
		b.movaps(b.xmm3, b.xmm0);
		b.je(walking);
		b.mov(b.rcx, b.ptr[b.At(runSpeed)]);
		b.mov(b.rcx, b.ptr[b.rcx]);
		b.mulss(b.xmm3, b.dword[b.rcx]);
		b.L(walking);
		b.mulss(b.xmm3, b.dword[b.At(twenty)]);
		b.mov(b.rcx, b.ptr[b.At(time)]);
		b.mulss(b.xmm3, b.dword[b.rcx]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(time, a_time);
		b.Value(twenty, k20);
		b.Value(runSpeed, a_runSpeed);
		return b.Finish();
	}

	Code LoadIni(std::uintptr_t a_return, const void* a_function)
	{
		Builder      b;
		Xbyak::Label back, function;
		b.mov(b.rcx, b.r14);
		b.call(b.ptr[b.At(function)]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(function, a_function);
		return b.Finish();
	}

	Code LoadScreen(std::uintptr_t a_return, std::uintptr_t a_skip, const void* a_filter, std::uintptr_t a_original)
	{
		Builder      b;
		Xbyak::Label back, skip, filter, original, load;
		b.mov(b.rcx, b.r14);
		b.call(b.ptr[b.At(filter)]);
		b.test(b.al, b.al);
		b.jne(load);
		b.jmp(b.ptr[b.At(skip)]);
		b.L(load);
		b.mov(b.rcx, b.rbp);
		b.call(b.ptr[b.At(original)]);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(skip, a_skip);
		b.Value(filter, a_filter);
		b.Value(original, a_original);
		return b.Finish();
	}

	Code UpdateBudget(std::uintptr_t a_return, const void* a_function)
	{
		Builder      b;
		Xbyak::Label back, function;
		b.call(b.ptr[b.At(function)]);
		b.movss(b.xmm6, b.xmm0);
		b.jmp(b.ptr[b.At(back)]);
		b.Value(back, a_return);
		b.Value(function, a_function);
		return b.Finish();
	}
}
