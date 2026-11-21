#include "exe_patch.h"

#include <bit>

#include "x64/emitter.h"
#include "x64/inject_jump_into.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;
static float TimeStepScale;

void PatchFishing(PatchExecData& execData, bool adjustTimersForTurbo) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    // use unscaled timestep
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14034DFA8, .En107 = 0x140357B58});

        // Inject pos:
        // ->#  movaps  xmmword ptr [rax-58h], xmm9         44 0F 29 48 A8
        //   #  movaps  xmmword ptr [rax-68h], xmm10        44 0F 29 50 98
        //   #  movaps  xmm10, xmm1                         44 0F 28 D1
        //      movaps  xmmword ptr [rax-78h], xmm11        44 0F 29 58 88
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::R15, codespace);

        std::memcpy(codespace, inject.OverwrittenInstructions.data(), 10);
        codespace += 10;

        // TimeStepScale = RealTimeStep / ScaledTimeStep
        Emit_MOV_R64_IMM64(codespace, R64::R15, std::bit_cast<uint64_t>(&RealTimeStep));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM10, R64::R15);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM9, R64::R15);
        Emit_DIVSS_XMM_XMM(codespace, XMM::XMM9, XMM::XMM1);
        Emit_MOV_R64_IMM64(codespace, R64::R15, std::bit_cast<uint64_t>(&TimeStepScale));
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::R15, XMM::XMM9);

        Emit_MOV_R64_IMM64(codespace, R64::R15, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::R15);

        execData.Codespace = codespace;
    }

    // use regular timestep for certain animations/transitions
    BranchHelper4Byte jScaleAnimationDuration;
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;

        // multiply transition duration by (RealTimeStep / ScaledTimeStep)
        jScaleAnimationDuration.SetTarget(codespace);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RDI, 0x2dc);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(&TimeStepScale));
        Emit_MULSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RDI, XMM::XMM1, 0x2dc);

        Emit_JMP_R64(codespace, R64::RDX);

        execData.Codespace = codespace;
    }
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;

        // Inject pos:
        // ->#  mov     dword ptr [rdi+2DCh], 3FE66666h     C7 87 DC 02 00 00 66 66 E6 3F
        //   #  mov     [rdi+2E0h], r15b                    44 88 BF E0 02 00 00
        //      mov     dword ptr [rdi+2D8h], 15h           C7 87 D8 02 00 00 15 00 00 00
        //      jmp     def_140357C8F                       E9 ?? ?? ?? ??
        char* const addresses[] = {
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14034E462, .En107 = 0x140358012}), // case 1: AniFishStart
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14034E494, .En107 = 0x140358044}), // case 2: (...)
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14034F6E9, .En107 = 0x140359299}), // case 20: AniFishEnd
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14034F81B, .En107 = 0x1403593CB}), // case 23: AniAfter
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14034F968, .En107 = 0x140359518}), // case 24: AniFishResult
        };

        for (auto& addressInjectPos : addresses) {
            const auto inject = InjectJumpIntoCode<17, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);
        
            std::memcpy(codespace,
                        inject.OverwrittenInstructions.data(),
                        inject.OverwrittenInstructions.size());
            codespace += inject.OverwrittenInstructions.size();

            Emit_MOV_R64_IMM64(codespace, R64::RDX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
            jScaleAnimationDuration.WriteJump(codespace, JC::JMP);
        }

        execData.Codespace = codespace;
    }
    if (adjustTimersForTurbo) {
        char* codespace = execData.Codespace;

        // Inject pos:
        // ->#  mov     eax, 4                              B8 04 00 00 00
        //   #  mov     dword ptr [rdi+2DCh], 3F800000h     C7 87 DC 02 00 00 00 00 80 3F
        //      mov     [rdi+2D8h], eax                     89 87 D8 02 00 00
        //      mov     [rdi+2E0h], r15b                    44 88  BF E0 02 00 00
        //      jmp     def_140357C8F                       E9 ?? ?? ?? ??
        char* const addresses[] = {
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14034E566, .En107 = 0x140358111}), // case 3: (AniFishStart)
        };

        for (auto& addressInjectPos : addresses) {
            const auto inject = InjectJumpIntoCode<15, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

            std::memcpy(codespace,
                        inject.OverwrittenInstructions.data(),
                        inject.OverwrittenInstructions.size());
            codespace += inject.OverwrittenInstructions.size();

            Emit_MOV_R64_IMM64(codespace, R64::RDX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
            jScaleAnimationDuration.WriteJump(codespace, JC::JMP);
        }

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3