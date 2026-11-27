#include "exe_patch.h"

#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;

void PatchTacticsMenuControls(PatchExecData& execData, bool adjustTimersForTurbo) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    const char* const addrIsButtonPressed =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1400F8120, .En107 = 0x1400F87A0});

    // use unscaled timestep
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14023BC95, .En107 = 0x1402422D5});

        // Inject pos:
        // ->#  movaps  xmmword ptr [rsp+0B0h], xmm7    0F 29 BC 24 B0 00 00 00
        //   #  movaps  xmm7, xmm1                      0F 28 F9
        //   #  test    r14, r14                        4D 85 F6
        //      jnz     short loc_1402422F1             75 0C
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        std::memcpy(codespace, inject.OverwrittenInstructions.data(), 8);
        codespace += 8;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM7, R64::RCX);

        Emit_TEST_R64_R64(codespace, R64::R14, R64::R14);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // move cursor faster while holding R1
    {
        char* codespace = execData.Codespace;
        char* addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14023BE85, .En107 = 0x1402424C5});

        const char* const addrCursorSpeed = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(1.8f));

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos - 47, 4);
        const uint64_t addrInputHandlerPtr = std::bit_cast<uint64_t>(addressInjectPos - 43) + offset;

        // Inject pos:
        //   *  mov     rcx, cs:qword_140C53290         48 8B 0D ?? ?? ?? ??
        //      ...
        //      movss   xmm9, dword ptr [rsp+120h]      F3 44 0F 10 8C 24 20 01 00 00
        //      xorps   xmm0, xmm0                      0F 57 C0
        // ->#  cvtss2sd xmm0, xmm7                     F3 0F 5A C7
        //   #  movss   xmm7, dword ptr [rsp+124h]      F3 0F 10 BC 24 24 01 00 00
        //      divsd   xmm0, cs:qword_14080B060        F2 0F 5E 05 ?? ?? ?? ??
        //      xorps   xmm7, cs:xmmword_1407EF640      0F 57 3D ?? ?? ?? ??
        //      cvtpd2ps xmm8, xmm0                     66 44 0F 5A C0
        //      mulss   xmm9, xmm8                      F3 45 0F 59 C8
        //      mulss   xmm7, xmm8                      F3 41 0F 59 F8
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jmpBack;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrInputHandlerPtr));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        WriteInstruction24(codespace, 0x4533c0);    // xor r8d, r8d
        WriteInstruction24(codespace, 0x41b101);    // mov r9b, 1
        WriteInstruction32(codespace, 0x418d5005);  // lea edx, [r8+5]
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrIsButtonPressed));
        Emit_CALL_R64(codespace, R64::RAX);
        Emit_TEST_R8_R8(codespace, R8::AL, R8::AL);
        jmpBack.WriteJump(codespace, JC::JZ);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrCursorSpeed));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM7, R64::RCX);

        jmpBack.SetTarget(codespace);
        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3