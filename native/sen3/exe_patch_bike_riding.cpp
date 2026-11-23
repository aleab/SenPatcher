#include "exe_patch.h"

#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
extern float RealTimeStep;

void PatchBikeRiding(PatchExecData& execData) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    char* const addrGetSettings =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140599240, .En107 = 0x1405A55B0});
    char* const addrGetDisableCamAutoCenter =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1405991C0, .En107 = 0x1405A5530});

    // use Left Stick Y (W/S on keyboard) to accelerate and brake/reverse
    {
        char* codespace = execData.Codespace;
        char* const address = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1402D3069, .En107 = 0x1402DA8D9});

        int32_t offset = 0;
        std::memcpy(&offset, address + 3, 4);
        const uint64_t addrInputHandlerPtr = std::bit_cast<uint64_t>(address + 7) + offset; // cs:qword_140C53290

        std::memcpy(&offset, address + 37, 4);
        const uint64_t addrDword1 = std::bit_cast<uint64_t>(address + 41) + offset;         // cs:dword_1407FA310
        std::memcpy(&offset, address + 45, 4);
        const uint64_t addrDword2 = std::bit_cast<uint64_t>(address + 49) + offset;         // cs:dword_1407F0448
        std::memcpy(&offset, address + 58, 4);
        const uint64_t addrJmpReverse = std::bit_cast<uint64_t>(address + 62) + offset;     // loc_1402DA99D

        std::memcpy(&offset, address + 89, 4);
        const uint64_t addrDword3 = std::bit_cast<uint64_t>(address + 93) + offset;         // cs:dword_1407F5620
        offset = static_cast<int32_t>(*(address + 96));
        const uint64_t addrJmpAccelerate = std::bit_cast<uint64_t>(address + 97) + offset;  // loc_1402DA945

        const char* const addrDeadzoneBack = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(-0.01f));
        const char* const addrDeadzoneFwd = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(0.01f));

        // re-order instructions
        PageUnprotect page(logger, address, 11);
        std::memcpy(address, address + 13, 11);

        // Inject pos:
        // ->#  mov     rcx, cs:qword_140C53290         48 8B 0D ?? ?? ?? ??
        //   #  xor     r8d, r8d                        45 33 C0
        //   #  mov     r9b, 1                          41 B1 01
        //    * movss   xmm12, dword ptr [rax]          F3 44 0F 10 20
        //    * movss   xmm11, dword ptr [rax+4]        F3 44 0F 10 58 04
        //      lea     edx, [r8+4]                     41 8D 50 04
        //      call    isButtonPressed                 E8 ?? ?? ?? ??
        //    1 movss   xmm1, cs:dword_1407FA310        F3 0F 10 0D ?? ?? ?? ??
        //    2 movss   xmm3, cs:dword_1407F0448        F3 0F 10 1D ?? ?? ?? ??
        //      movss   dword ptr [rbp-50h], xmm1       F3 0F 11 4D B0
        //      test    al, al                          84 C0
        //   j1 jnz     loc_1402DA99D                   0F 85 ?? ?? ?? ??
        //      ...
        //      call    isButtonPressed                 E8 ?? ?? ?? ??
        //    3 movss   xmm14, cs:dword_1407F5620       F3 44 0F 10 35 ?? ?? ?? ??
        //      test    al, al                          84 C0
        //   j2 jnz     short loc_1402DA945             75 0B
        char* const addressInjectPos = address + 11;
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jReverse, jAccelerate, j0;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrDeadzoneBack));
        WriteInstruction32(codespace, 0x440f2f19); // comiss xmm11, dword ptr [rcx]
        jReverse.WriteJump(codespace, JC::JBE);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrDeadzoneFwd));
        WriteInstruction32(codespace, 0x440f2f19); // comiss xmm11, dword ptr [rcx]
        jAccelerate.WriteJump(codespace, JC::JAE);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrInputHandlerPtr);
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RAX);
        Emit_XOR_R64_R64(codespace, R64::R8, R64::R8);
        Emit_MOV_R8_IMM8(codespace, R8::R9B, 1);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        // accelerate
        jAccelerate.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrDword3);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM14, R64::RCX);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrJmpAccelerate);
        j0.WriteJump(codespace, JC::JMP);

        // reverse
        jReverse.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, addrJmpReverse);

        j0.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrDword1);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RCX);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrDword2);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM3, R64::RCX);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RBP, XMM::XMM1, -0x50);

        Emit_XORPS_XMM_XMM(codespace, XMM::XMM11, XMM::XMM11);
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }

    // disable camera auto-centering
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1402D43F2, .En107 = 0x1402DBC62});

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 10, 4);
        const uint64_t addrSubroutine = std::bit_cast<uint64_t>(addressInjectPos + 14) + offset;

        offset = static_cast<int32_t>(*(addressInjectPos - 1));
        const uint64_t addrJmpLoc = std::bit_cast<uint64_t>(addressInjectPos) + offset;

        // Inject pos:
        //      jbe     short loc_1402DBCB9             76 57
        // ->#  movss   xmm6, dword ptr [r15+1FE4h]     F3 41 0F 10 B7 E4 1F 00 00
        //   #  call    sub_1402A7CD0                   E8 ?? ?? ?? ??
        //      addss   xmm6, cs:flt_1407EF598          F3 0F 58 35 ?? ?? ?? ??
        //      movss   xmm7, dword ptr [rax+79Ch]      F3 0F 10 B8 9C 07 00 00
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jmpBack;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrGetSettings));
        Emit_CALL_R64(codespace, R64::RCX);
        Emit_MOV_R64_R64(codespace, R64::RCX, R64::RAX);
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrGetDisableCamAutoCenter));
        Emit_CALL_R64(codespace, R64::RAX);
        Emit_TEST_R8_R8(codespace, R8::AL, R8::AL);
        jmpBack.WriteJump(codespace, JC::JZ);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrJmpLoc);
        Emit_JMP_R64(codespace, R64::RCX);

        jmpBack.SetTarget(codespace);
        std::memcpy(codespace, inject.OverwrittenInstructions.data(), 9);
        codespace += 9;
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrSubroutine);
        Emit_CALL_R64(codespace, R64::RCX);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3