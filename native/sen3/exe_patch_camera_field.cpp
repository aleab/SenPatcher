#include "exe_patch.h"

#include <bit>

#include "x64/emitter.h"
#include "x64/inject_jump_into.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;

void PatchFieldCamera(PatchExecData& execData, bool adjustTimersForTurbo) {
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
}
} // namespace SenLib::Sen3