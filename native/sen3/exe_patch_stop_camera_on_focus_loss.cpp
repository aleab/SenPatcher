#include "exe_patch.h"

#include <bit>

#include "x64/emitter.h"
#include "x64/inject_jump_into.h"

namespace SenLib::Sen3 {
static char IsFocused = 0;

void PatchStopCameraOnFocusLoss(PatchExecData& execData) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    char* const addrGameState = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x141D43E00, .En107 = 0x141D59FA0});

    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1400F7BEE, .En107 = 0x1400F826E});
        char* const addressReturnPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1400F7F1D, .En107 = 0x1400F859D});

        // Inject pos:
        // ->#  mov     rax, [rsi+1290h]        48 8B 86 90 12 00 00
        //   #  mov     r8d, [rax+164h]         44 8B 80 64 01 00 00
        //      mov     ecx, [rax+168h]         8B 88 68 01 00 00
        //      mov     eax, r8d                41 8B C0
        //      cdq                             99
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jReturn, jNotFocused, jFocused, j0;

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&IsFocused));
        Emit_XORPS_XMM_XMM(codespace, XMM::XMM6, XMM::XMM6);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrGameState));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        Emit_TEST_R64_R64(codespace, R64::RCX, R64::RCX);
        jNotFocused.WriteJump(codespace, JC::JZ);
        WriteInstruction48(codespace, 0x8a89e01c0000);      // mov  cl, byte ptr [rcx+1CE0h]
        Emit_TEST_R8_R8(codespace, R8::CL, R8::CL);
        jFocused.WriteJump(codespace, JC::JNZ);

        // not focused: return [0,0]
        jNotFocused.SetTarget(codespace);
        WriteInstruction24(codespace, 0xc60000);            // mov  byte ptr [rax], 0
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RDI, XMM::XMM6);     // dx = 0
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RDI, XMM::XMM6, 4);  // dy = 0
        jReturn.WriteJump(codespace, JC::JMP);

        // focused: check if this is the first frame we're back in focus
        jFocused.SetTarget(codespace);
        WriteInstruction16(codespace, 0x8a08);              // mov  cl, byte ptr [rax]
        WriteInstruction24(codespace, 0xc60001);            // mov  byte ptr [rax], 1
        Emit_TEST_R8_R8(codespace, R8::CL, R8::CL);
        j0.WriteJump(codespace, JC::JNZ);

        // just got focus: clear raw mouse [dx,dy] and return [0,0]
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RDI, XMM::XMM6);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RDI, XMM::XMM6, 4);
        WriteInstruction56(codespace, 0x488b8690120000);    // mov rax, qword ptr [rsi+1290h]
        WriteInstruction48(codespace, 0xc78064010000);      // mov dword ptr [rax+164h], 0  (raw mouse dx = 0)
        WriteInstruction32(codespace, 0);
        WriteInstruction48(codespace, 0xc78068010000);      // mov dword ptr [rax+168h], 0  (raw mouse dy = 0)
        WriteInstruction32(codespace, 0);

        jReturn.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressReturnPos));
        Emit_JMP_R64(codespace, R64::RCX);

        j0.SetTarget(codespace);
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