#include "exe_patch.h"

#include "x64/emitter.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
void PatchSelectSepithMassWhenOpeningExchange(PatchExecData& execData) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    {
        // Inject pos:
        //      xor     r8d, r8d                45 33 C0
        //      lea     rax, [rcx+430h]         48 8D 81 30 04 00 00
        //      mov     [rcx+45Ch], r8d         44 89 81 5C 04 00 00
        //      mov     edx, 8                  BA 08 00 00 00
        // ->#  nopw                            66 66 0F 1F 84 00 00 00 00 00
        char* address = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14044A276, .En107 = 0x1404560A6}) + 1;

        PageUnprotect page(logger, address, 9);
        WriteInstruction64(address, 0xc7815e0400000700); // mov word ptr [rcx+45Eh], 7
        *address = static_cast<char>(0x90);
    }
}
} // namespace SenLib::Sen3