#include "exe_patch.h"

#include <algorithm>
#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;

static char RawMouseInput = 0;

void PatchMapControls(PatchExecData& execData,
                      bool invertMapCameraYAxis,
                      float mapCameraMinTiltDeg,
                      float defaultMapZoomLevel,
                      float minimapZoomLevel,
                      float worldMapCursorSpeed,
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

    #pragma region AREA MAP

    // use unscaled timestep (camera rotation)
    {
        const char* const addrCameraRotationFactor = execData.Codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(execData.Codespace, std::bit_cast<uint32_t>(2.0f));

        // Y input axis
        if (adjustTimersForTurbo || invertMapCameraYAxis) {
            char* codespace = execData.Codespace;
            char* const addressInjectPos =
                GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396D54, .En107 = 0x1403A0C03});

            // Inject pos:
            //      movss   xmm1, dword ptr [rsp+0E4h]      F3 0F 10 8C 24 E4 00 00 00
            //      movss   xmm2, cs:dword_1407F1BEC        F3 0F 10 15 ?? ?? ?? ??
            // ->#  mulss   xmm1, xmm7                      F3 0F 59 CF
            //   #  mulss   xmm1, xmm2                      F3 0F 59 CA
            //   #  addss   xmm1, dword ptr [rbx+298h]      F3 0F 58 8B 98 02 00 00
            const auto inject = InjectJumpIntoCode<16, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

            if (invertMapCameraYAxis) {
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrXmmSignMaskPackedSingle));
                Emit_XORPS_XMM_XmmwordPtrR64(codespace, XMM::XMM1, R64::RCX);
            }

            if (adjustTimersForTurbo) {
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
                Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);
                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrCameraRotationFactor));
                Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);
            } else {
                std::memcpy(codespace, inject.OverwrittenInstructions.data(), 4);
                codespace += 4;
            }
        
            std::memcpy(codespace,
                        inject.OverwrittenInstructions.data() + 4,
                        inject.OverwrittenInstructions.size() - 4);
            codespace += (inject.OverwrittenInstructions.size() - 4);

            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
            Emit_JMP_R64(codespace, R64::RCX);

            execData.Codespace = codespace;
        }

        // X input axis
        if (adjustTimersForTurbo) {
            char* codespace = execData.Codespace;
            char* const addressInjectPos =
                GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396DA9, .En107 = 0x1403A0C58});

            // Inject pos:
            //      movss   xmm0, dword ptr [rbx+29Ch]      F3 0F 10 83 9C 02 00 00
            //      movss   xmm1, dword ptr [rsp+0E0h]      F3 0F 10 8C 24 E0 00 00 00
            // ->#  mulss   xmm1, xmm7                      F3 0F 59 CF
            //   #  mulss   xmm1, xmm2                      F3 0F 59 CA
            //   #  subss   xmm0, xmm1                      F3 0F 5C C1
            const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RCX, codespace);

            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
            Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrCameraRotationFactor));
            Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);

            std::memcpy(codespace,
                        inject.OverwrittenInstructions.data() + 4,
                        inject.OverwrittenInstructions.size() - 4);
            codespace += (inject.OverwrittenInstructions.size() - 4);

            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
            Emit_JMP_R64(codespace, R64::RCX);

            execData.Codespace = codespace;
        }
    }

    // use unscaled timestep (camera panning)
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396E3D, .En107 = 0x1403A0CEC});

        const char* const addrCameraPanningFactor = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(2.5f));

        // Inject pos:
        // ->#  mulss   xmm9, xmm7                      F3 44 0F 59 ??
        //   #  mov     [rsp+64h], edi                  89 7C 24 64
        //   #  mulss   xmm11, xmm7                     F3 44 0F 59 DF
        //      mulss   xmm9, cs:dword_140802490        F3 44 0F 59 ?? ?? ?? ?? ??
        //      mulss   xmm11, cs:dword_140802490       F3 44 0F 59 1D ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        std::memcpy(codespace, inject.OverwrittenInstructions.data() + 5, 4);
        codespace += 4;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrCameraPanningFactor));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);

        const XMM xmm = IsGameVersionJp(version) ? XMM::XMM10 : XMM::XMM9;
        Emit_MULSS_XMM_XMM(codespace, xmm, XMM::XMM0);
        Emit_MULSS_XMM_XMM(codespace, XMM::XMM11, XMM::XMM0);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // use unscaled timestep (camera zoom)
    {
        const char* const addrCameraZoomFactor = execData.Codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(execData.Codespace, std::bit_cast<uint32_t>(4.0f));

        // zoom+
        if (adjustTimersForTurbo) {
            char* codespace = execData.Codespace;
            char* const addressInjectPos =
                GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396C67, .En107 = 0x1403A0B16});

            // Inject pos:
            // ->#  subss   xmm1, xmm7                      F3 0F 5C CF
            //   #  comiss  xmm0, xmm1                      0F 2F C1
            //   #  movss   dword ptr [rbx+2A0h], xmm1      F3 0F 11 8B A0 02 00 00
            const auto inject = InjectJumpIntoCode<15, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
            Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM2, R64::RCX);
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrCameraZoomFactor));
            Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM2, R64::RCX);

            Emit_SUBSS_XMM_XMM(codespace, XMM::XMM1, XMM::XMM2);

            std::memcpy(codespace,
                        inject.OverwrittenInstructions.data() + 4,
                        inject.OverwrittenInstructions.size() - 4);
            codespace += (inject.OverwrittenInstructions.size() - 4);

            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
            Emit_JMP_R64(codespace, R64::RCX);

            execData.Codespace = codespace;
        }

        // zoom-
        if (adjustTimersForTurbo) {
            char* codespace = execData.Codespace;
            char* const addressInjectPos =
                GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396CA5, .En107 = 0x1403A0B54});

            // Inject pos:
            // ->#  movaps  xmm0, xmm7                      0F 28 C7
            //   #  addss   xmm0, dword ptr [rbx+2A0h]      F3 0F 58 83 A0 02 00 00
            //   #  comiss  xmm0, cs:dword_1407FA334        0F 2F 05 ?? ?? ?? ??
            const auto inject = InjectJumpIntoCode<18, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
            Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrCameraZoomFactor));
            Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);

            std::memcpy(codespace, inject.OverwrittenInstructions.data() + 3, 8);
            codespace += 8;

            int32_t disp32 = 0;
            std::memcpy(&disp32, inject.OverwrittenInstructions.data() + 14, 4);
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress) + disp32);
            WriteInstruction24(codespace, 0x0f2f01); // comiss xmm0, dword ptr [rcx]

            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
            Emit_JMP_R64(codespace, R64::RCX);

            execData.Codespace = codespace;
        }
    }

    // change minimum tilt
    mapCameraMinTiltDeg = std::clamp(fmodf(fabsf(mapCameraMinTiltDeg), 360.0f), 0.0f, 45.0f);
    if (mapCameraMinTiltDeg < 45.0f) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396D81, .En107 = 0x1403A0C30});

        const char* const addrMinCameraTilt = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(mapCameraMinTiltDeg));

        // Inject pos:
        // ->#  movss   xmm0, cs:dword_1407FF83C            F3 0F 10 05 ?? ?? ?? ??
        //   #  comiss  xmm0, xmm1                          0F 2F C1
        //   #  jbe     short loc_1403A0C47                 76 0A
        //      mov     dword ptr [rbx+298h], 42340000h     C7 83 98 02 00 00 00 00 34 42
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte j0;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrMinCameraTilt));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        WriteInstruction24(codespace, 0x0f2fc1); // comiss xmm0, xmm1
        j0.WriteJump(codespace, JC::JBE);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        j0.SetTarget(codespace);
        uint32_t offset = static_cast<uint32_t>(inject.OverwrittenInstructions.back());
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress) + offset); // loc_1403A0C47
        Emit_JMP_R64(codespace, R64::RCX);

        // Inject pos:
        //      movss   xmm0, cs:dword_1407FF83C            F3 0F 10 05 ?? ?? ?? ??
        //      comiss  xmm0, xmm1                          0F 2F C1
        //      jbe     short loc_1403A0C47                 76 0A
        // ->#  mov     dword ptr [rbx+298h], 42340000h     C7 83 98 02 00 00 00 00 34 42
        char* const address = inject.JumpBackAddress + 6;
        PageUnprotect page(logger, address, 4);
        std::memcpy(address, addrMinCameraTilt, 4);

        execData.Codespace = codespace;
    }

    // fix default tilt to 45deg
    {
        // Inject pos:
        // ->#  mov     qword ptr [rbx+298h], 41F00000h     48 C7 83 98 02 00 00 00 00 F0 41
        char* address = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1403905F2, .En107 = 0x14039A4A2}) + 7;

        const uint32_t uDefaultTiltDeg = std::bit_cast<uint32_t>(45.0f);
        PageUnprotect page(logger, address, 4);
        std::memcpy(address, &uDefaultTiltDeg, 4);
    }

    // change default zoom level
    defaultMapZoomLevel = std::clamp(fabsf(defaultMapZoomLevel), 0.5f, 2.5f);
    if (defaultMapZoomLevel != 1.0f) {
        // Inject pos:
        //      mov     rsi, [rsp+0A8h]                     48 8B B4 24 A8 00 00 00
        // ->#  mov     dword ptr [rbx+2A0h], 3F800000h     C7 83 A0 02 00 00 00 00 80 3F
        char* address = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140390783, .En107 = 0x14039A633}) + 6;

        const uint32_t uDefaultZoomLevel = std::bit_cast<uint32_t>(defaultMapZoomLevel);
        PageUnprotect page(logger, address, 4);
        std::memcpy(address, &uDefaultZoomLevel, 4);
    }

    // change minimap zoom level
    minimapZoomLevel = std::clamp(fabsf(minimapZoomLevel), 0.5f, 2.5f);
    if (minimapZoomLevel != 2.5f) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1403932BA, .En107 = 0x14039D16A});

        const char* const addrMinimapZoomLevel = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(minimapZoomLevel * 200.0f));

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 9, 4);
        const uint64_t addrSubroutine = std::bit_cast<uint64_t>(addressInjectPos + 13) + offset;

        // Inject pos:
        //      movss   xmm1, cs:dword_1407EF570            F3 0F 10 0D ?? ?? ?? ??
        //      mov     rcx, rbx                            48 8B CB
        // ->#  movss   xmm7, cs:dword_14080B1A0            F3 0F 10 3D ?? ?? ?? ??
        //   #  call    sub_140216CE0                       E8 ?? ?? ?? ??
        //      movss   xmm1, cs:flt_1407EF5A0              F3 0F 10 0D ?? ?? ?? ??
        //      mov     dword ptr [rbx+120h], 3F800000h     C7 83 20 01 00 00 00 00 80 3F
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RAX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrMinimapZoomLevel));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM7, R64::RAX);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrSubroutine);
        Emit_CALL_R64(codespace, R64::RAX);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }

    // close map with d-pad down
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396C01, .En107 = 0x1403A0AB1});

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 3, 4);
        const uint64_t addrIsButtonPressedRcx = std::bit_cast<uint64_t>(addressInjectPos + 7) + offset;

        std::memcpy(&offset, addressInjectPos + 18, 4);
        const uint64_t addrIsButtonPressed = std::bit_cast<uint64_t>(addressInjectPos + 22) + offset;

        std::memcpy(&offset, addressInjectPos + 26, 4);
        const uint64_t addrJnz = std::bit_cast<uint64_t>(addressInjectPos + 30) + offset;

        // Inject pos:
        // ->#  mov     rcx, cs:qword_140C53290     48 8B 0D ?? ?? ?? ??
        //   #  lea     edx, [rdi+9]                8D 57 09
        //   #  mov     r9b, 1                      41 B1 01
        //      lea     r8d, [rdi+1]                44 8D 47 01
        //      call    isButtonPressed             E8 ?? ?? ?? ??
        //      test    al, al                      84 C0
        //      jnz     loc_1403A0B7C               0F 85 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte j0;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrIsButtonPressedRcx);
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        WriteInstruction24(codespace, 0x8d570e);    // lea  edx, [rdi+14]
        WriteInstruction24(codespace, 0x41b100);    // mov  r9b, 0
        WriteInstruction32(codespace, 0x448d4701);  // lea  r8d, [rdi+1]
        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrIsButtonPressed);
        Emit_CALL_R64(codespace, R64::RAX);
        WriteInstruction16(codespace, 0x84c0);      // test al, al
        j0.WriteJump(codespace, JC::JZ);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrJnz);
        Emit_JMP_R64(codespace, R64::RCX);

        j0.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrIsButtonPressedRcx);
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data() + 7,
                    inject.OverwrittenInstructions.size() - 7);
        codespace += (inject.OverwrittenInstructions.size() - 7);
        
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }

    // use raw mouse deltas
    if (useRawMouseInput) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396D36, .En107 = 0x1403A0BE5});

        const float k = 1.0f / 6.0f;
        const float fixedTimestep = 1.0f / 60.0f;

        const char* const addrRawMouseDeltaK = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(k * fixedTimestep));

        int32_t offset;
        std::memcpy(&offset, addressInjectPos + 9, 4);
        const uint64_t addrGetAnalogInputAxes = std::bit_cast<uint64_t>(addressInjectPos + 13) + offset;

        PageUnprotect page(logger, addressInjectPos - 5, 4);
        std::memcpy(addressInjectPos - 5, addressInjectPos, 4);

        // Inject pos:
        //      mov     rcx, cs:qword_140C53290         48 8B 0D ?? ?? ?? ??
        //      lea     rdx, [rsp+0E0h]                 48 8D 94 24 E0 00 00 00
        //      xor     r9d, r9d                        45 33 C9
        //   #  mov     [rsp+28h], rdi                  48 89 7C 24 28
        // ->#  mov     [rsp+20h], edi                  89 7C 24 20
        //   #  lea     r8d, [r9+1]                     45 8D 41 01
        //   #  call    getAnalogInputAxes              E8 ?? ?? ?? ??
        //      movss   xmm1, dword ptr [rsp+0E4h]      F3 0F 10 8C 24 E4 00 00 00
        //      movss   xmm2, cs:dword_1407F1BEC        F3 0F 10 15 ?? ?? ?? ??
        //   X  mulss   xmm1, xmm7                      F3 0F 59 CF
        //   X  mulss   xmm1, xmm2                      F3 0F 59 CA
        //   X  addss   xmm1, dword ptr [rbx+298h]      F3 0F 58 8B 98 02 00 00
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos - 1, R64::RAX, codespace);

        BranchHelper1Byte jMouseSensitivity, jmpBack;

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&RawMouseInput));
        WriteInstruction40(codespace, 0x4889442428);        // mov [rsp+28h], rax
        WriteInstruction32(codespace, 0x458d4101);          // lea r8d, [r9+1]
        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrGetAnalogInputAxes);
        Emit_CALL_R64(codespace, R64::RAX);

        WriteInstruction64(codespace, 0x83bc24e000000000);  // cmp dword ptr [rsp+0E0h], 0
        jMouseSensitivity.WriteJump(codespace, JC::JNZ);
        WriteInstruction64(codespace, 0x83bc24e400000000);  // cmp dword ptr [rsp+0E4h], 0
        jmpBack.WriteJump(codespace, JC::JZ);

        // if (dx != 0 || dy != 0), then multiply by (MouseSensitivity / RawMouseDeltaDivisor)
        jMouseSensitivity.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrGetInputSettings));
        Emit_CALL_R64(codespace, R64::RCX);
        Emit_MOV_R64_R64(codespace, R64::RCX, R64::RAX);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrGetMouseSensitivity));
        Emit_CALL_R64(codespace, R64::RAX);

        // [rsp+0E0h] = (dx * MouseSensitivity) / k
        // [rsp+0E4h] = (dy * MouseSensitivity) / k
        Emit_MOVD_XMM_R32(codespace, XMM::XMM1, R32::EAX);
        WriteInstruction24(codespace, 0x0f5bc9);            // cvtdq2ps xmm1, xmm1
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrRawMouseDeltaK));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);

        // framerate-independent mouse speed
        if (adjustTimersForTurbo) {
            Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
            Emit_DIVSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);
        } else {
            Emit_DIVSS_XMM_XMM(codespace, XMM::XMM1, XMM::XMM7);
        }

        Emit_MOVSS_XMM_XMM(codespace, XMM::XMM2, XMM::XMM1);
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RSP, 0xE0);
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM2, R64::RSP, 0xE4);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RSP, XMM::XMM1, 0xE0);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RSP, XMM::XMM2, 0xE4);

        jmpBack.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    #pragma endregion

    #pragma region WORLD MAP

    // use unscaled timestep
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14033EAE0, .En107 = 0x1403485E4});

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 9, 4);
        const uint64_t addrk = std::bit_cast<uint64_t>(addressInjectPos + 13) + offset;

        // Inject pos:
        //      xorps   xmm0, xmm0                      0F 57 C0
        // ->#  cvtss2sd xmm0, xmm12                    F3 41 0F 5A C4
        //   #  divsd   xmm0, cs:qword_14081B990        F2 0F 5E 05 ?? ?? ?? ??
        //      cvtpd2ps xmm6, xmm0                     66 0F 5A F0
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&RealTimeStep));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        WriteInstruction32(codespace, 0xf30f5ac0); // cvtss2sd xmm0, xmm0
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrk);
        Emit_DIVSD_XMM_QwordPtrR64(codespace, XMM::XMM0, R64::RCX);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // invert camera Y axis
    if (invertMapCameraYAxis) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14033ED03, .En107 = 0x14034880A});

        // Inject pos:
        //      movss   dword ptr [rbp+58h], xmm0       F3 0F 11 45 58
        // ->#  movss   xmm1, dword ptr [rax+4]         F3 0F 10 48 04
        //   #  movss   xmm0, dword ptr [rbx+94Ch]      F3 0F 10 83 4C 09 00 00
        //      minss   xmm0, cs:dword_1407F57A0        F3 0F 5D 05 ?? ?? ?? ??
        //      movss   dword ptr [rbp+5Ch], xmm1       F3 0F 11 4D 5C
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::R8, codespace);

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::R8, std::bit_cast<uint64_t>(addrXmmSignMaskPackedSingle));
        Emit_XORPS_XMM_XmmwordPtrR64(codespace, XMM::XMM1, R64::R8);

        Emit_MOV_R64_IMM64(codespace, R64::R8, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::R8);

        execData.Codespace = codespace;
    }

    // panning speed
    worldMapCursorSpeed = std::clamp(fabsf(worldMapCursorSpeed), 0.1f, 2.0f);
    if (worldMapCursorSpeed != 1.0f)  {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14033EECC, .En107 = 0x1403489D3});

        const char* const addrWorldMapCursorSpeed = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(worldMapCursorSpeed));

        // Inject pos:
        //      movss   xmm3, cs:dword_140807E8C    F3 0F 10 1D ?? ?? ?? ??
        // ->#  mulss   xmm8, xmm6                  F3 44 0F 59 C6
        //   #  mulss   xmm2, xmm6                  F3 0F 59 D6
        //   #  ucomiss xmm8, xmm11                 45 0F 2E C3
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrWorldMapCursorSpeed));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM8, R64::RCX);
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM2, R64::RCX);

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    #pragma endregion
}
} // namespace SenLib::Sen3