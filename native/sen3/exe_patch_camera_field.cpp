#include "exe_patch.h"

#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;
static char RawMouseInput = 0;

void PatchFieldCamera(PatchExecData& execData, bool useRawMouseInput, bool adjustTimersForTurbo) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    // use unscaled timestep
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14020E070, .En107 = 0x140214190});

        // Inject pos:
        // ->#  movaps  xmmword ptr [rax-98h], xmm11    44 0F 29 98 68 FF FF FF
        //   #  movaps  xmm11, xmm1                     44 0F 28 D9
        //      call    sub_1402A7D00                   E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RCX, codespace);

        std::memcpy(codespace, inject.OverwrittenInstructions.data(), 8);
        codespace += 8;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM11, R64::RCX);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // use raw mouse input
    //   pretty much already using raw deltas, but still doing deadzone bullshit...
    if (useRawMouseInput) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14020E0F6, .En107 = 0x140214216});

        // Inject pos:
        // ->#  mov     [rsp+28h], r12                  4C 89 64 24 28
        //   #  xor     r9d, r9d                        45 33 C9
        //   #  mov     [rsp+20h], r12d                 44 89 64 24 20
        //      movzx   esi, word ptr [rcx+20DEEAh]     0F B7 B1 ?? DE 20 00
        //      movzx   ebp, word ptr [rcx+20DEE8h]     0F B7 A9 ?? DE 20 00
        //      lea     r8d, [r12+1]                    45 8D 44 24 01
        //      call    getAnalogInputAxes              E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RAX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&RawMouseInput));
        WriteInstruction24(codespace, 0xc60000);        // mov byte ptr [rax], 0
        WriteInstruction40(codespace, 0x4889442428);    // mov [rsp+28h], rax

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data() + 5,
                    inject.OverwrittenInstructions.size() - 5);
        codespace += (inject.OverwrittenInstructions.size() - 5);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }
    if (useRawMouseInput) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14020E191, .En107 = 0x1402142B1});

        // Inject pos:
        //      mov     r14d, r12d                  45 8B F4
        //      mov     rcx, cs:qword_140C53290     48 8B 0D ?? ?? ?? ??
        // ->#  movzx   eax, al                     0F B6 C0
        //   #  cmovz   r14d, eax                   44 0F 44 F0
        //   #  test    byte ptr [rcx+368Ch], 4     F6 81 8C 36 00 00 04
        //      jnz     loc_1402147EC               0F 85 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::R8, codespace);

        BranchHelper1Byte jmpBack;

        std::memcpy(codespace, inject.OverwrittenInstructions.data(), 7);
        codespace += 7;
        Emit_MOV_R64_IMM64(codespace, R64::R8, std::bit_cast<uint64_t>(&RawMouseInput));
        WriteInstruction32(codespace, 0x41803800);          // cmp byte ptr [r8], 0
        jmpBack.WriteJump(codespace, JC::JZ);

        Emit_MOV_R64_IMM64(codespace, R64::R14, 1);

        jmpBack.SetTarget(codespace);
        std::memcpy(codespace, inject.OverwrittenInstructions.data() + 7, 7);
        codespace += 7;
        Emit_MOV_R64_IMM64(codespace, R64::R8, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::R8);

        execData.Codespace = codespace;
    }

    // framerate-independent mouse speed
    const char* const addrFixedTimestep = execData.Codespace;
    HyoutaUtils::MemWrite::WriteAdvUInt32(execData.Codespace, std::bit_cast<uint32_t>(1.0f / 60.0f));
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14020E448, .En107 = 0x140214568});

        // Inject pos:
        //      call    getMouseSensitivity             E8 ?? ?? ?? ??
        //      imul    eax, [rsp+150h]                 0F AF 84 24 50 01 00 00
        //      movss   xmm7, cs:dword_1407F5620        F3 0F 10 3D ?? ?? ?? ??
        //      movd    xmm0, eax                       66 0F 6E C0
        //      cvtdq2ps xmm0, xmm0                     0F 5B C0
        // ->#  divss   xmm0, xmm7                      F3 0F 5E C7
        //   #  movss   dword ptr [rdi+244h], xmm0      F3 0F 11 87 44 02 00 00
        const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RCX, codespace);

        Emit_DIVSS_XMM_XMM(codespace, XMM::XMM0, XMM::XMM7);
        Emit_DIVSS_XMM_XMM(codespace, XMM::XMM0, XMM::XMM11);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrFixedTimestep));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RDI, XMM::XMM0, 0x244);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14020E486, .En107 = 0x1402145A6});

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 4, 4);
        const uint64_t addrDword = std::bit_cast<uint64_t>(addressInjectPos + 8) + offset;

        // Inject pos:
        //      call    getMouseSensitivity             E8 ?? ?? ?? ??
        //      imul    eax, [rsp+160h]                 0F AF 84 24 60 01 00 00
        //      movd    xmm0, eax                       66 0F 6E C0
        //      cvtdq2ps xmm0, xmm0                     0F 5B C0
        //      divss   xmm0, xmm7                      F3 0F 5E C7
        // ->#  movss   xmm7, cs:dword_1407EF570        F3 0F 10 3D ?? ?? ?? ??
        //   #  movss   dword ptr [rbx], xmm0           F3 0F 11 03
        const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RCX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrDword);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM7, R64::RCX);
        Emit_DIVSS_XMM_XMM(codespace, XMM::XMM0, XMM::XMM11);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrFixedTimestep));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RBX, XMM::XMM0);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3