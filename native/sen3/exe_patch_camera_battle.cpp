#include "exe_patch.h"

#include <algorithm>
#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;

static char BattleStarted = 0;

void PatchBattleCamera(PatchExecData& execData,
                       bool disableBattleCameraIdleRotation,
                       bool disableBattleCameraTiltReset,
                       float defaultBattleCameraTiltDeg,
                       float pointerSpeedFactor1,
                       float pointerSpeedFactor2,
                       bool adjustTimersForTurbo) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    const char* const addrGetInputSettings =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14012DD70, .En107 = 0x1401312F0});
    const char* const addrGetMouseSensitivity =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14012DE70, .En107 = 0x1401313F0});
    const char* const addrIsButtonPressedRcx =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140C3D290, .En107 = 0x140C53290});
    const char* const addrIsButtonPressed =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1400F8120, .En107 = 0x1400F87A0});

    // disable idle rotation
    if (disableBattleCameraIdleRotation) {
        // Inject pos:
        //      cmp     byte ptr [rbx+1A5h], 0          80 BB A5 01 00 00 00
        // ->#  jz      short loc_1401FCD5A             74 0B
        //      subss   xmm6, dword ptr [rbx+1A8h]      F3 0F 5C B3 A8 01 00 00
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401F6EFD, .En107 = 0x1401FCD4D});

        PageUnprotect page(logger, addressInjectPos, 1);
        *addressInjectPos = static_cast<char>(0xeb); // jz -> jmp
    }

    // disable tilt reset
    if (disableBattleCameraTiltReset) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401F9257, .En107 = 0x1401FF0A7});

        // Inject pos:
        // ->#  mov     [rcx+170h], edi                     89 B9 70 01 00 00
        //   #  mov     [rcx+178h], edi                     89 B9 78 01 00 00
        //      mov     dword ptr [rcx+17Ch], 3F800000h     C7 81 7C 01 00 00 00 00 80 3F
        //      mov     dword ptr [rcx+180h], 3F800000h     C7 81 80 01 00 00 00 00 80 3F
        const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RAX, codespace);

        // The subroutine at 0x1401FEF80 (en) seems to reset a bunch of variables related to the
        // battle camera to their default values and it's called at the start of every battle.

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&BattleStarted));
        WriteInstruction24(codespace, 0x408838); // mov byte ptr [rax], dil

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }
    if (disableBattleCameraTiltReset) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FAF4B, .En107 = 0x140200D9B});

        // Inject pos:
        // ->#  movss   dword ptr [rsp+48h], xmm13      F3 44 0F 11 6C 24 48
        //   #  movss   dword ptr [rsp+4Ch], xmm12      F3 44 0F 11 64 24 4C
        //      movss   dword ptr [rsp+50h], xmm15      F3 44 0F 11 7C 24 50
        //      mov     r9d, 3                          41 B9 03 00 00 00
        //      movaps  xmm2, xmm7                      0F 28 D7
        //      lea     rdx, [rsp+48h]                  48 8D 54 24 48
        //      mov     rcx, rdi                        48 8B CF
        //      call    setBattleCameraRotation         E8 ?? ?? ?? ??
        //   >  ...
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        // SM state == 1|2: player turn / battle start (?)
        //    Skip the setBattleCameraRotation call, but not if this is the first time in this
        //    battle that the SM enters this state.

        BranchHelper1Byte jSkip;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&BattleStarted));
        WriteInstruction16(codespace, 0x8a01);      // mov al, byte ptr [rcx]
        Emit_TEST_R8_R8(codespace, R8::AL, R8::AL);
        jSkip.WriteJump(codespace, JC::JNZ);

        WriteInstruction24(codespace, 0xc60101);    // mov byte ptr [rcx], 1
        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        jSkip.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressInjectPos + 43));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }
    
    // change default camera tilt
    defaultBattleCameraTiltDeg = std::clamp(fmodf(fabsf(defaultBattleCameraTiltDeg), 360.0f), 0.0f, 40.0f);
    if (defaultBattleCameraTiltDeg != 5.0f) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FAE0D, .En107 = 0x140200C5D});

        const char* const addrDefaultCameraTiltDeg = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(defaultBattleCameraTiltDeg));

        // Inject pos:
        // ->#  movss   xmm13, dword ptr [rdi+120h]     F3 44 0F 10 AF 20 01 00 00
        //   #  movaps  xmm12, xmm8                     45 0F 28 E0
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrDefaultCameraTiltDeg));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM13, R64::RCX);
        
        std::memcpy(codespace, inject.OverwrittenInstructions.data() + 9, 4);
        codespace += 4;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // use unscaled timestep * mouse sensitivity
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FA354, .En107 = 0x1402001A4});

        const char* const addrSensitivityMult = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(0.34f));

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 8, 4);
        const uint64_t addrSubroutine = std::bit_cast<uint64_t>(addressInjectPos + 12) + offset;

        // Inject pos:
        // ->#  movaps  xmm1, xmm11                 41 0F 28 CB
        //   #  mov     rcx, rsi                    48 8B CE
        //   #  call    sub_140202560               E8 ?? ?? ?? ??
        //      call    sub_1402A7D00               E8 ?? ?? ?? ??
        //      cmp     byte ptr [rsi+97h], 0       80 BE 97 00 00 00 00
        const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RCX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrGetInputSettings));
        Emit_CALL_R64(codespace, R64::RAX);
        Emit_MOV_R64_R64(codespace, R64::RCX, R64::RAX);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrGetMouseSensitivity));
        Emit_CALL_R64(codespace, R64::RAX);

        // MouseSensitivity * SensitivityMult * timestep

        Emit_MOVD_XMM_R32(codespace, XMM::XMM1, R32::EAX);
        WriteInstruction24(codespace, 0x0f5bc9); // cvtdq2ps xmm1, xmm1

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrSensitivityMult));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RAX);

        if (adjustTimersForTurbo) {
            Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&RealTimeStep));
            Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RAX);
        } else {
            Emit_MULSS_XMM_XMM(codespace, XMM::XMM1, XMM::XMM11);
        }

        // overwritten instructions
        Emit_MOV_R64_R64(codespace, R64::RCX, R64::RSI);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrSubroutine);
        Emit_CALL_R64(codespace, R64::RAX);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }

    // pointer sensitivity - use unscaled timestep
    pointerSpeedFactor1 = pointerSpeedFactor1 == 0.0f ? 1.0f : fabsf(pointerSpeedFactor1);
    pointerSpeedFactor2 = pointerSpeedFactor2 == 0.0f ? 1.0f : fabsf(pointerSpeedFactor2);
    if (pointerSpeedFactor1 != 1.0f || pointerSpeedFactor2 != 1.0f || adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14018CFB0, .En107 = 0x1401919C0});

        const char* const addrPointerSpeedFactor1 = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(pointerSpeedFactor1));

        const char* const addrPointerSpeedFactor2 = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(pointerSpeedFactor2));

        // Inject pos:
        // ->#  movaps  xmmword ptr [rax-88h], xmm13    44 0F 29 A8 78 FF FF FF
        //   #  movaps  xmmword ptr [rsp+70h], xmm15    44 0F 29 7C 24 70
        //   #  movaps  xmm15, xmm2                     44 0F 28 FA
        const auto inject = InjectJumpIntoCode<18, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size() - 4);
        codespace += (inject.OverwrittenInstructions.size() - 4);

        if (pointerSpeedFactor1 != 1.0f || pointerSpeedFactor2 != 1.0f) {
            if (pointerSpeedFactor1 == pointerSpeedFactor2) {
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrPointerSpeedFactor1));
                Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM15, R64::RCX);
            } else {
                BranchHelper1Byte j0, j1;

                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrIsButtonPressedRcx));
                Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
                WriteInstruction24(codespace, 0x4533c0);    // xor r8d, r8d
                WriteInstruction24(codespace, 0x41b101);    // xor r9b, 1
                WriteInstruction32(codespace, 0x418d5005);  // lea edx, [r8+5]
                Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrIsButtonPressed));
                Emit_CALL_R64(codespace, R64::RAX);
                Emit_TEST_R8_R8(codespace, R8::AL, R8::AL);

                j0.WriteJump(codespace, JC::JZ);
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrPointerSpeedFactor2));
                j1.WriteJump(codespace, JC::JMP);
                j0.SetTarget(codespace);
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrPointerSpeedFactor1));
                j1.SetTarget(codespace);
                Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM15, R64::RCX);
            }

            if (adjustTimersForTurbo) {
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
                Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM15, R64::RCX);
            } else {
                Emit_MULSS_XMM_XMM(codespace, XMM::XMM15, XMM::XMM2); // timestep
            }
        } else {
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
            Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM15, R64::RCX);
        }

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3