#include "exe_patch.h"

#include <bit>

#include "util/memwrite.h"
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