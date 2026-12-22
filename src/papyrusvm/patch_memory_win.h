#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

namespace skyshim::papyrusvm::patchmemory
{
	using PatchLogFn = void (*)(const char* fmt, ...);

	enum class WriteIntent : std::uint8_t
	{
		Install,
		Rollback,
	};

	enum class WriteFailure : std::uint8_t
	{
		None,
		InvalidSpan,
		ProtectMakeWritable,
		ProtectRestore,
		ProtectVerify,
		FlushCache,
	};

	struct WriteOutcome
	{
		bool         ok{ false };
		WriteFailure failure{ WriteFailure::None };
	};

	[[nodiscard]] bool SpanFitsSinglePage(std::uintptr_t a_address, std::size_t a_length);

	[[nodiscard]] bool CapturePageProtection(std::uintptr_t a_address, std::uint32_t* a_outProtectRaw);

	[[nodiscard]] bool ProtectionEquals(std::uintptr_t a_address, std::uint32_t a_expectedRaw, PatchLogFn a_log, const char* a_label);

	[[nodiscard]] WriteOutcome WriteSpan(std::uintptr_t a_dst, std::span<const std::uint8_t> a_src, WriteIntent a_intent,
		std::uint32_t a_expectedProtectRaw, PatchLogFn a_log, const char* a_label);

	namespace test
	{
		enum class InjectFailure
		{
			None,
			CaptureProtect,
			ProtectMakeWritable,
			ProtectRestore,
			ProtectVerifyMismatch,
			FlushCache,
		};

		void        SetInjectFailure(InjectFailure a_failure);
		void        ClearInjectFailure();
		InjectFailure GetInjectFailure();
	}
}