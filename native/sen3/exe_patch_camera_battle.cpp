#include "exe_patch.h"

#include <algorithm>
#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;
static float TimeStepScale;

static char BattleStarted = 0;
static char RawMouseInput = 0;

void PatchBattleCamera(PatchExecData& execData,
                       bool disableBattleCameraIdleRotation,
                       bool disableBattleCameraTiltReset,
                       float defaultBattleCameraTiltDeg,
                       float pointerSpeedFactor1,
                       float pointerSpeedFactor2,
                       bool useRawMouseInput,
                       bool adjustTimersForTurbo) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    // xmmword 80000000800000008000000080000000h        00 00 00 80 00 00 00 80 00 00 00 80 00 00 00 80
    const char* const addrXmmSignMaskPackedSingle =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1407E2590, .En107 = 0x1407EF640});

    const char* const addrGetInputSettings =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14012DD70, .En107 = 0x1401312F0});
    const char* const addrGetMouseSensitivity =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14012DE70, .En107 = 0x1401313F0});
    const char* const addrInputHandlerPtr =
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
        WriteInstruction24(codespace, 0x803900);    // cmp byte ptr [rcx], 0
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
    if (disableBattleCameraTiltReset) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FBFE8, .En107 = 0x140201E38});

        // Inject pos:
        // ->#  movss   dword ptr [rsp+48h], xmm13      F3 44 0F 11 6C 24 48
        //   #  movss   dword ptr [rsp+4Ch], xmm12      F3 44 0F 11 64 24 4C
        //      movss   dword ptr [rsp+50h], xmm15      F3 44 0F 11 7C 24 50
        //      mov     r9d, 2                          41 B9 02 00 00 00
        //      movaps  xmm2, xmm7                      0F 28 D7
        //      lea     rdx, [rsp+48h]                  48 8D 54 24 48
        //      mov     rcx, rdi                        48 8B CF
        //      call    setBattleCameraRotation         E8 ?? ?? ?? ??
        //   >  ...
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        // SM state == 15: enemy turn
        //    Skip during mech battles

        BranchHelper1Byte jmpBack;

        WriteInstruction32(codespace, 0x488b4f10);          // mov rcx, [rdi+10h]
        WriteInstruction56(codespace, 0x80b9cd2f000000);    // cmp byte [rcx+2FCDh], 0
        jmpBack.WriteJump(codespace, JC::JZ);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&BattleStarted));
        WriteInstruction24(codespace, 0x803900);            // cmp byte ptr [rcx], 0
        jmpBack.WriteJump(codespace, JC::JZ);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressInjectPos + 43));
        Emit_JMP_R64(codespace, R64::RCX);

        jmpBack.SetTarget(codespace);
        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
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

                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrInputHandlerPtr));
                Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
                WriteInstruction24(codespace, 0x4533c0);    // xor r8d, r8d
                WriteInstruction24(codespace, 0x41b101);    // mov r9b, 1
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

    // use raw mouse deltas
    if (useRawMouseInput) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401F6BCC, .En107 = 0x1401FCA1C});
        char* const addressSkipPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401F6C19, .En107 = 0x1401FCA69});

        const char* const addrRawMouseDeltaK = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(0.0095f));

        int32_t offset;
        std::memcpy(&offset, addressInjectPos + 10, 4);
        const uint64_t addrGetAnalogInputAxes = std::bit_cast<uint64_t>(addressInjectPos + 14) + offset;

        PageUnprotect page(logger, addressInjectPos - 5, 5);
        std::memcpy(addressInjectPos - 5, addressInjectPos, 5);

        // Inject pos:
        //      movaps  xmmword ptr [r11-58h], xmm10                45 0F 29 53 A8
        //      lea     r8d, [rax+1]                                44 8D 40 01
        //   #  mov     [rsp+28h], rax                              48 89 44 24 28
        // ->#  movaps  xmmword ptr [r11-78h], xmm12                45 0F 29 63 88
        //   #  mov     [rsp+20h], eax                              89 44 24 20
        //   #  call    getAnalogInputAxes                          E8 ?? ?? ?? ??
        //      movss   xmm9, dword ptr [rsp+0C0h]                  F3 44 0F 10 8C 24 C0 00 00 00
        //      movss   xmm8, dword ptr [rsp+0C4h]                  F3 44 0F 10 84 24 C4 00 00 00
        //      ...
        //    > movss   xmm7, dword ptr [rsi]                       F3 0F 10 3E
        //      movss   xmm6, dword ptr [rsi+4]                     F3 0F 10 76 04
        //      movss   xmm12, dword ptr cs:xmmword_1407EF640       F3 44 0F 10 25 C5 2B 5F 00
        //      jb      loc_1401FCB1A                               0F 82 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RAX, codespace);

        BranchHelper1Byte jNotMouseOrZero, jSkip, jmpBack;

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&RawMouseInput));
        WriteInstruction24(codespace, 0xc60000);            // mov byte ptr [rax], 0
        WriteInstruction40(codespace, 0x4889442428);        // mov [rsp+28h], rax
        WriteInstruction64(codespace, 0xc744242000000000);  // mov dword ptr [rsp+20h], 0
        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrGetAnalogInputAxes);
        Emit_CALL_R64(codespace, R64::RAX);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RawMouseInput));
        WriteInstruction24(codespace, 0x803900);            // cmp byte ptr [rcx], 0
        jNotMouseOrZero.WriteJump(codespace, JC::JZ);

        // if we get here, then we are using a mouse and (dx != 0 || dy != 0)

        // multiply deltas by MouseSensitivity
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrGetInputSettings));
        Emit_CALL_R64(codespace, R64::RCX);
        Emit_MOV_R64_R64(codespace, R64::RCX, R64::RAX);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrGetMouseSensitivity));
        Emit_CALL_R64(codespace, R64::RAX);

        Emit_MOVD_XMM_R32(codespace, XMM::XMM9, R32::EAX);
        WriteInstruction32(codespace, 0x450f5bc9);          // cvtdq2ps xmm9, xmm9
        Emit_MOVSS_XMM_XMM(codespace, XMM::XMM8, XMM::XMM9);
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM9, R64::RSP, 0xc0); // dx
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM8, R64::RSP, 0xc4); // dy

        // skip deadzone check and variable sensitivity bullshit
        // originally, XMM10 = sqrt(dx^2 + dy^2) and
        //             deltaRotation = XMM10 * dx * 40 * f(CameraSensitivity)
        WriteInstruction8(codespace, 0xf9);                 // stc: set CF=1, so we jump to loc_1401FCB1A
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrRawMouseDeltaK));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM10, R64::RCX);
        jSkip.WriteJump(codespace, JC::JMP);

        // either using a controller or both deltas are 0
        jNotMouseOrZero.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, 0x7fffffff);
        WriteInstruction56(codespace, 0x858c24c0000000);    // test dword ptr [rsp+0C0h], ecx
        jmpBack.WriteJump(codespace, JC::JNZ);
        WriteInstruction56(codespace, 0x858c24c4000000);    // test dword ptr [rsp+0C4h], ecx
        jmpBack.WriteJump(codespace, JC::JNZ);

        // both deltas are 0, skip a bunch of instructions but make sure we don't jump to loc_1401FCB1A
        // CF is already 0 here
        Emit_XORPS_XMM_XMM(codespace, XMM::XMM8, XMM::XMM8);
        Emit_XORPS_XMM_XMM(codespace, XMM::XMM9, XMM::XMM9);
        jSkip.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressSkipPos));
        Emit_JMP_R64(codespace, R64::RCX);

        // using a controller
        jmpBack.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // use unscaled timestep
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FA354, .En107 = 0x1402001A4});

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

        // TimeStepScale = ScaledTimeStep / RealTimeStep
        Emit_MOVSS_XMM_XMM(codespace, XMM::XMM1, XMM::XMM11);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&RealTimeStep));
        Emit_DIVSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RAX);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&TimeStepScale));
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RAX, XMM::XMM1);

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size() - 5);
        codespace += (inject.OverwrittenInstructions.size() - 5);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrSubroutine);
        Emit_CALL_R64(codespace, R64::RAX);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }

    // use unscaled timestep || raw mouse input
    if (adjustTimersForTurbo || useRawMouseInput) {
        char* codespace = execData.Codespace;

        // Inject pos:
        // ->#  movss   dword ptr [rsp+50h], xmm0       F3 0F 11 44 24 50
        //   #  mov     r9d, 2                          41 B9 02 00 00 00
        //      movss   xmm2, cs:dword_1408ED91C        F3 0F 10 15 ?? ?? ?? ??
        //      lea     rdx, [rsp+48h]                  48 8D 54 24 48
        //      mov     rcx, rdi                        48 8B CF
        //      call    setBattleCameraRotation         E8 ?? ?? ?? ??
        char* const addresses[3] = {
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FB073, .En107 = 0x140200EC3}),
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FBC57, .En107 = 0x140201AA7}),
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FC31E, .En107 = 0x14020216E}),
        };

        for (auto& address : addresses) {
            const auto inject = InjectJumpIntoCode<12>(logger, address, R64::RCX, codespace);

            std::memcpy(codespace,
                        inject.OverwrittenInstructions.data(),
                        inject.OverwrittenInstructions.size());
            codespace += inject.OverwrittenInstructions.size();

            if (useRawMouseInput) {
                BranchHelper1Byte j0;
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RawMouseInput));
                WriteInstruction24(codespace, 0x803900); // cmp byte ptr [rcx], 0
                j0.WriteJump(codespace, JC::JZ);

                // if using mouse input, then use t=0 in SetBattleCameraRotation()
                Emit_XORPS_XMM_XMM(codespace, XMM::XMM2, XMM::XMM2);
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress + 8));
                Emit_JMP_R64(codespace, R64::RCX);

                j0.SetTarget(codespace);
            }

            // use unscaled timestep
            if (adjustTimersForTurbo) {
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&TimeStepScale));
                Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM2, R64::RCX);

                PageUnprotect page(logger, inject.JumpBackAddress + 2, 1);
                *(inject.JumpBackAddress + 2) = static_cast<char>(0x59); // movss -> mulss
            }

            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
            Emit_JMP_R64(codespace, R64::RCX);
        }

        execData.Codespace = codespace;
    }
    if (adjustTimersForTurbo || useRawMouseInput) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FBB45, .En107 = 0x140201995});

        int32_t offset;
        std::memcpy(&offset, addressInjectPos + 10, 4);
        const uint64_t addrDword = std::bit_cast<uint64_t>(addressInjectPos + 14) + offset;

        // Inject pos:
        //      movss   dword ptr [rbp-7Ch], xmm10      F3 44 0F 11 55 84
        //      movss   dword ptr [rbp-78h], xmm6       F3 0F 11 75 88
        // ->#  mov     r9d, 2                          41 B9 02 00 00 00
        //   #  movss   xmm6, cs:dword_1407EF578        F3 0F 10 35 ?? ?? ?? ??
        //      movaps  xmm2, xmm6                      0F 28 D6
        //      lea     rdx, [rbp-80h]                  48 8D 55 80
        //      mov     rcx, rdi                        48 8B CF
        //      call    setBattleCameraPosition         E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        std::memcpy(codespace, inject.OverwrittenInstructions.data(), 6);
        codespace += 6;

        BranchHelper1Byte jmpBack, j0;

        if (useRawMouseInput) {
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RawMouseInput));
            WriteInstruction24(codespace, 0x803900); // cmp byte ptr [rcx], 0
            j0.WriteJump(codespace, JC::JZ);

            Emit_XORPS_XMM_XMM(codespace, XMM::XMM6, XMM::XMM6);
            jmpBack.WriteJump(codespace, JC::JMP);

            j0.SetTarget(codespace);
        }

        // use unscaled timestep
        if (adjustTimersForTurbo) {
            Emit_MOV_R64_IMM64(codespace, R64::RCX, addrDword);
            Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM6, R64::RCX);
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&TimeStepScale));
            Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM6, R64::RCX);
        }

        jmpBack.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);
        
        execData.Codespace = codespace;
    }

    // stop unintended (?) camera movement when scrolling through items/crafts/arts list and over entries targeting ALL
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1401FBC08, .En107 = 0x140201A58});

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 4, 4);
        const uint64_t addrDword1 = std::bit_cast<uint64_t>(addressInjectPos + 8) + offset; // cs:dword_1407EF67C

        std::memcpy(&offset, addressInjectPos + 12, 4);
        const uint64_t addrDword2 = std::bit_cast<uint64_t>(addressInjectPos + 16) + offset; // cs:dword_1407FA33C

        offset = static_cast<int32_t>(*(addressInjectPos - 1));
        const uint64_t addrJmp = std::bit_cast<uint64_t>(addressInjectPos) + offset; // loc_140201A70

        // Inject pos:
        //      sub     cl, 1Fh                     80 E9 1F
        //      cmp     cl, 1                       80 F9 01
        //      ja      loc_140201A70               77 18
        // ->#  movss   xmm2, cs:dword_1407EF67C    F3 0F 10 15 ?? ?? ?? ??
        //   #  movss   xmm1, cs:dword_1407FA33C    F3 0F 10 0D ?? ?? ?? ??
        //      mov     rcx, rdi                    48 8B CF
        //      call    sub_1401FCDB0               E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<16, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jmpBack;

        WriteInstruction56(codespace, 0x83bfa00100000a); // cmp dword ptr [rdi+1A0h], 10
        jmpBack.WriteJump(codespace, JC::JZ);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrJmp);
        Emit_JMP_R64(codespace, R64::RCX);

        jmpBack.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrDword1);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM2, R64::RCX);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrDword2);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3