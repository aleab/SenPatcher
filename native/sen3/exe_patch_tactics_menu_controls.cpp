#include "exe_patch.h"

#include <bit>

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
}
} // namespace SenLib::Sen3