#include "exe_patch.h"

#include "x86/emitter.h"
#include "x86/inject_jump_into.h"

namespace SenLib::Sen1 {
void PatchSelectSepithMassWhenOpeningExchange(PatchExecData& execData) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x86;
    using JC = JumpCondition;

    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, 0x6AA750, 0x6AC150);

        // Inject pos:
        // ->#  xor     eax, eax            33 C0
        //   #  mov     [ecx+288h], eax     89 81 88 02 00 00
        //      lea     eax, [ecx+244h]     8D 81 44 02 00 00
        //      mov     edx, 8              BA 08 00 00 00
        //      jmp     short loc_6AC170    EB 0B
        const auto inject = InjectJumpIntoCode<8, PaddingInstruction::Nop>(logger, addressInjectPos, codespace);

        Emit_MOV_DwordPtrR32PlusOffset_IMM32(codespace, R32::ECX, 0x288, 0x70000);

        BranchHelper4Byte jmpBack;
        jmpBack.SetTarget(inject.JumpBackAddress);
        jmpBack.WriteJump(codespace, JC::JMP);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen1