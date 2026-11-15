#include "exe_patch.h"

#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"

namespace SenLib::Sen3 {
void PatchButtonActivationFrequency(PatchExecData& execData) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    char* const addrRoundfAddr = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1407DDA60, .En107 = 0x1407EAA48});

    // Fix button activation frequency (when holding down a button, e.g. in list menus like arts & crafts)
    // RESULTS in higher frequency at higher fps, and lower frequency at lower fps.
    // Check IsButtonPressed at 0x1400F87D9 [en] (branch where r8d == 2)
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1400F8794, .En107 = 0x1400F8E14});
        char* const addressSkipPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1400F8888, .En107 = 0x1400F8F08});

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 25, 4);
        const uint64_t addrGetPerformanceCounterFrequency = std::bit_cast<uint64_t>(addressInjectPos + 29) + offset;

        std::memcpy(&offset, addressInjectPos + 33, 4);
        const uint64_t addrOne = std::bit_cast<uint64_t>(addressInjectPos + 37) + offset; // cs:qword_1408ED948 (1.0)

        const char* const addrK = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt64(codespace, std::bit_cast<uint64_t>(11.0));

        // Inject pos:
        // ->#  movaps  xmm8, xmm1                          44 0F 28 C1
        //   #  mov     dword ptr [rcx+1D80h], 2            C7 81 80 1D 00 00 02 00 00 00
        //      mov     dword ptr [rcx+1D7Ch], 8            C7 81 7C 1D 00 00 08 00 00 00
        //      call    GetPerformanceCounterFrequency      E8 ?? ?? ?? ??
        //      movsd   xmm6, cs:qword_1408ED948            F2 0F 10 35 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        std::memcpy(codespace, inject.OverwrittenInstructions.data(), 4);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrGetPerformanceCounterFrequency);
        Emit_CALL_R64(codespace, R64::RCX);

        // XMM0 = 1.0 / (pcf * k)
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrOne);
        Emit_MOVSD_XMM_QwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        Emit_MOVSD_XMM_QwordPtrR64(codespace, XMM::XMM6, R64::RAX, 32);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrK));
        Emit_MULSD_XMM_QwordPtrR64(codespace, XMM::XMM6, R64::RCX);
        Emit_DIVSD_XMM_XMM(codespace, XMM::XMM0, XMM::XMM6);

        // EAX = max(4, (int)roundf(XMM0))
        WriteInstruction32(codespace, 0x660f5ac0);          // cvtpd2ps xmm0, xmm0
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrRoundfAddr));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        Emit_CALL_R64(codespace, R64::RCX);
        WriteInstruction32(codespace, 0xf30f2cc8);          // cvttss2si ecx, xmm0
        WriteInstruction40(codespace, 0xb804000000);        // mov      eax, 4
        WriteInstruction16(codespace, 0x39c1);              // cmp      ecx, eax
        WriteInstruction24(codespace, 0x0f4fc1);            // cmovg    eax, ecx

        // [rbx+1D80h] = EAX
        // [rbx+1D7Ch] = EAX * 4
        WriteInstruction48(codespace, 0x8983801d0000);      // mov  dword ptr [rbx+1D80h], eax
        WriteInstruction56(codespace, 0x8d048500000000);    // lea  eax, dword ptr [rax*4]
        WriteInstruction48(codespace, 0x89837c1d0000);      // mov  dword ptr [rbx+1D7Ch], eax

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressSkipPos));
        Emit_JMP_R64(codespace, R64::RCX);

        // NOP out the rest of the skipped code
        PageUnprotect page(logger, inject.JumpBackAddress, addressSkipPos - inject.JumpBackAddress);
        for (auto i = 0; i < addressSkipPos - inject.JumpBackAddress; ++i) {
            *(inject.JumpBackAddress + i) = static_cast<char>(0x90);
        }

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3