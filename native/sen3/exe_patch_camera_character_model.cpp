#include "exe_patch.h"

#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;
static char RawMouseInput = 0;

void PatchCharacterModelCamera(PatchExecData& execData, bool useRawMouseInput, bool adjustTimersForTurbo) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    const char* const addrGetInputSettings =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14012DD70, .En107 = 0x1401312F0});
    const char* const addrGetMouseSensitivity =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14012DE70, .En107 = 0x1401313F0});

    // use unscaled timestep
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1402195E1, .En107 = 0x14021F7D1});

        // Inject pos:
        // ->#  mulss   xmm6, dword ptr [rsp+118h]      F3 0F 59 B4 24 18 01 00 00
        //   #  movss   xmm1, dword ptr [rbx+3C4h]      F3 0F 10 8B C4 03 00 00
        //      mulss   xmm6, cs:dword_1408089D0        F3 0F 59 35 ?? ?? ?? ??
        //      addss   xmm6, dword ptr [rbx+3C0h]      F3 0F 58 B3 C0 03 00 00
        //      minss   xmm6, xmm13                     F3 41 0F 5D F5
        //      maxss   xmm10, xmm6                     F3 44 0F 5F D6
        //      movss   dword ptr [rbx+3C0h], xmm10     F3 44 0F 11 93 C0 03 00 00
        //   #  movss   xmm10, dword ptr [rsp+118h]     F3 44 0F 10 94 24 18 01 00 00
        const auto inject = InjectJumpIntoCode<17, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data() + 9,
                    inject.OverwrittenInstructions.size() - 9);
        codespace += (inject.OverwrittenInstructions.size() - 9);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM6, R64::RCX);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;

        // ->#  movss   xmm10, dword ptr [rsp+118h]     F3 44 0F 10 94 24 18 01 00 00
        PageUnprotect page(logger, addressInjectPos + 52 + 4, 6);
        *(addressInjectPos + 52 + 4) = static_cast<char>(0x11); // F3 44 0F 10 11: movss xmm10, dword ptr [rcx]
        for (auto i = 1; i <= 5; ++i) {
            *(addressInjectPos + 52 + 4 + i) = static_cast<char>(0x90);
        }
    }
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140219659, .En107 = 0x14021F849});
        char* const addressPaddingPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1402199A3, .En107 = 0x14021FB93});

        // Inject pos:
        //      movss   dword ptr [rbx+3C4h], xmm0      F3 0F 11 83 C4 03 00 00
        //      mov     sil, 1                          40 B6 01
        //    _ jmp     loc_14021F853                   EB 0A
        // ->#_ movss   xmm10, dword ptr [rsp+118h]     F3 44 0F 10 94 24 18 01 00 00
        //      mov     rcx, cs:qword_140C53290         48 8B 0D ?? ?? ?? ??
        //      xor     r8d, r8d                        45 33 C0
        const auto inject = InjectJumpIntoCode2Step<10, 12, PaddingInstruction::Nop>(logger, addressInjectPos, addressPaddingPos, R64::RCX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM10, R64::RCX);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // use raw mouse deltas, framerate-independent mouse speed
    if (useRawMouseInput) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140219554, .En107 = 0x14021F744});

        // Inject pos:
        //      movaps  xmmword ptr [rsp+60h], xmm14    44 0F 29 74 24 60
        // ->#  mov     [rsp+28h], rbp                  48 89 6C 24 28
        //   #  movaps  xmmword ptr [rsp+50h], xmm15    44 0F 29 7C 24 50
        //   #  mov     [rsp+20h], ebp                  89 6C 24 20
        //      lea     r8d, [r9+1]                     45 8D 41 01
        //      call    getAnalogInputAxes              E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<15, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RAX, codespace);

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
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140219584, .En107 = 0x14021F774});

        char* const addressJmp1 = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1402195E1, .En107 = 0x14021F7D1});
        char* const addressJmp0 = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140219659, .En107 = 0x14021F849});

        const float k = 0.15f;
        const float fixedTimestep = 1.0f / 60.0f;

        const char* const addrRawMouseDeltaK = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(k * fixedTimestep));

        // Inject pos:
        //      call    getAnalogInputAxes                          E8 ?? ?? ?? ??
        //      movss   xmm7, dword ptr [rsp+38h]                   F3 0F 10 7C 24 38
        //      movsd   xmm14, qword ptr cs:xmmword_1408EE2A0       F2 44 0F 10 35 ?? ?? ?? ??
        //      movss   xmm15, cs:dword_1407F403C                   F3 44 0F 10 3D ?? ?? ?? ??
        // ->#  cvtps2pd xmm0, xmm7                                 0F 5A C7
        //   #  andps   xmm0, xmm14                                 41 0F 54 C6
        //   #  cvtpd2ps xmm1, xmm0                                 66 0F 5A C8
        //   #  comiss  xmm15, xmm1                                 44 0F 2F F9
        //      jb      loc_14021F78E                               72 09
        //      ...
        //      call    sqrtf                                       E8 ?? ?? ?? ??
        //      comiss  xmm0, cs:dword_1407EF554                    0F 2F 05 ?? ?? ?? ??
        //      jbe     loc_14021F849                               76 78
        //  j1> mulss   xmm6, dword ptr [rsp+118h]                  F3 0F 59 B4 24 18 01 00 00
        //      ...
        //  j0> movss   xmm10, dword ptr [rsp+118h]                 F3 44 0F 10 94 24 18 01 00 00
        //   X  mov     rcx, cs:qword_140C53290                     48 8B 0D ?? ?? ?? ??
        //   X  xor     r8d, r8d                                    45 33 C0
        //   X  mov     r9b, 1                                      41 B1 01
        //      lea     edx, [r8+6]                                 41 8D 50 06
        //      call    isButtonPressed                             E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<15, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jNotMouseOrZero, jmpBack;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RawMouseInput));
        WriteInstruction24(codespace, 0x803900);        // cmp byte ptr [rcx], 0
        jNotMouseOrZero.WriteJump(codespace, JC::JZ);

        // if we get here, then we are using a mouse and (dx != 0 || dy != 0)

        // multiply deltas by (MouseSensitivity * k)
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrGetInputSettings));
        Emit_CALL_R64(codespace, R64::RCX);
        Emit_MOV_R64_R64(codespace, R64::RCX, R64::RAX);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrGetMouseSensitivity));
        Emit_CALL_R64(codespace, R64::RAX);

        Emit_MOVD_XMM_R32(codespace, XMM::XMM6, R32::EAX);
        WriteInstruction24(codespace, 0x0f5bf6);        // cvtdq2ps xmm6, xmm6
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrRawMouseDeltaK));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM6, R64::RCX);

        if (adjustTimersForTurbo) {
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
            Emit_DIVSS_XMM_DwordPtrR64(codespace, XMM::XMM6, R64::RCX);
        } else {
            Emit_DIVSS_XMM_DwordPtrR64(codespace, XMM::XMM6, R64::RSP, 0x118);
        }

        Emit_MULSS_XMM_XMM(codespace, XMM::XMM7, XMM::XMM6);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RSP, XMM::XMM7, 0x38); // dx
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM6, R64::RSP, 0x3c);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RSP, XMM::XMM6, 0x3c); // dy

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressJmp1));
        Emit_JMP_R64(codespace, R64::RCX);

        // either using a controller or both deltas are 0
        jNotMouseOrZero.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, 0x7fffffff);
        WriteInstruction32(codespace, 0x854c2438);      // test dword ptr [rsp+38h], ecx
        jmpBack.WriteJump(codespace, JC::JNZ);
        WriteInstruction32(codespace, 0x854c243c);      // test dword ptr [rsp+3Ch], ecx
        jmpBack.WriteJump(codespace, JC::JNZ);

        // if (dx == 0 && dy == 0), just skip the deadzone checks
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressJmp0));
        Emit_JMP_R64(codespace, R64::RCX);

        // using a controller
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
