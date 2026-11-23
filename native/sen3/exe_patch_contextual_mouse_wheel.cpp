#include "exe_patch.h"

#include <bit>

#include "util/memwrite.h"
#include "x64/emitter.h"
#include "x64/inject_jump_into.h"

namespace SenLib::Sen3 {
void PatchContextualMouseWheel(PatchExecData& execData) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    const char* const addrInputHandlerPtr =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140C3D290, .En107 = 0x140C53290});

    // zoom in area map
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396C3E, .En107 = 0x1403A0AED});
        char* const addressSkipPos =
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140396D1F, .En107 = 0x1403A0BCE}); // loc_1403A0BCE

        const char* const addrMinZoomLevel = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(0.5f));

        const char* const addrMaxZoomLevel = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(2.5f));

        const char* const addrDeltaScaleFactor = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(800.0f));

        // Inject pos:
        // ->#  mov     rcx, cs:qword_140C53290     48 8B 0D ?? ?? ?? ??
        //   #  lea     edx, [rdi+5]                8D 57 05
        //   #  mov     r9b, 1                      41 B1 01
        //      xor     r8d, r8d                    45 33 C0
        //      call    isButtonPressed             E8 ?? ?? ?? ??
        //      test    al, al                      84 C0
        //      jz      short loc_1403A0B3A         74 34
        //      ...
        //      jmp     loc_1403A0BCE
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jClamp, jSkip, jmpBack;

        Emit_MOV_R64_IMM64(codespace, R64::RDX, std::bit_cast<uint64_t>(addrInputHandlerPtr));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RDX, R64::RDX);

        WriteInstruction56(codespace, 0x488b8a90120000);    // mov rcx, [rdx+1290h]
        WriteInstruction48(codespace, 0x8b816c010000);      // mov eax, dword ptr [rcx+16Ch]
        WriteInstruction16(codespace, 0x85c0);              // test eax, eax
        jmpBack.WriteJump(codespace, JC::JZ);

        Emit_MOVD_XMM_R32(codespace, XMM::XMM0, R32::EAX);
        WriteInstruction24(codespace, 0x0f5bc0);            // cvtdq2ps xmm0, xmm0

        // CurrentZoom = CurrentZoom - delta / k
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrDeltaScaleFactor));
        Emit_DIVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RBX, 0x2A0);
        Emit_SUBSS_XMM_XMM(codespace, XMM::XMM1, XMM::XMM0);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RBX, XMM::XMM1, 0x2A0);

        // CurrentZoom = clamp(CurrentZoom, MIN, MAX)
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrMinZoomLevel));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        WriteInstruction24(codespace, 0x0f2fc8);            // comiss, xmm1, xmm0
        jClamp.WriteJump(codespace, JC::JB);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrMaxZoomLevel));
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        WriteInstruction24(codespace, 0x0f2fc8);            // comiss, xmm1, xmm0
        jSkip.WriteJump(codespace, JC::JB);

        jClamp.SetTarget(codespace);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RBX, XMM::XMM0, 0x2A0);

        jSkip.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressSkipPos));
        Emit_JMP_R64(codespace, R64::RCX);

        jmpBack.SetTarget(codespace);
        Emit_MOV_R64_R64(codespace, R64::RCX, R64::RDX);
        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data() + 7,
                    inject.OverwrittenInstructions.size() - 7);
        codespace += (inject.OverwrittenInstructions.size() - 7);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }

    // zoom in world map
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14033EB01, .En107 = 0x140348605});
        char* const addressSkipPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14033ECC1, .En107 = 0x1403487C8});

        const char* const addrDeltaScaleFactor = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(400.0f));

        // Inject pos:
        //      mov     qword ptr [rbp+58h], 0      48 C7 45 58 00 00 00 00
        // ->#  mov     qword ptr [rbp+50h], 0      48 C7 45 50 00 00 00 00
        //   #  xorps   xmm11, xmm11                45 0F 57 DB
        //      cmp     [rbx+2], si                 66 39 73 02
        //      jnz     loc_1403486CF               0F 85 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jmpBack;

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrInputHandlerPtr));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        WriteInstruction56(codespace, 0x488b8990120000);    // mov rcx, [rcx+1290h]
        WriteInstruction48(codespace, 0x8b816c010000);      // mov eax, dword ptr [rcx+16Ch]
        WriteInstruction16(codespace, 0x85c0);              // test eax, eax
        jmpBack.WriteJump(codespace, JC::JZ);

        Emit_MOVD_XMM_R32(codespace, XMM::XMM0, R32::EAX);
        WriteInstruction24(codespace, 0x0f5bc0);            // cvtdq2ps xmm0, xmm0

        // CurrentZoom = CurrentZoom - delta / k
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrDeltaScaleFactor));
        Emit_DIVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM1, R64::RBX, 0x94C);
        Emit_SUBSS_XMM_XMM(codespace, XMM::XMM1, XMM::XMM0);
        Emit_MOVSS_DwordPtrR64_XMM(codespace, R64::RBX, XMM::XMM1, 0x94C);

        WriteInstruction16(codespace, 0x33ff);              // xor edi, edi
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressSkipPos));
        Emit_JMP_R64(codespace, R64::RCX);

        jmpBack.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // scroll through party list in shops
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140401B22, .En107 = 0x14040C4F2});

        int32_t offset = static_cast<int32_t>(*(addressInjectPos + 35));
        const uint64_t addJmpSkip = std::bit_cast<uint64_t>(addressInjectPos + 36) + offset; // loc_14040C554

        // Inject pos:
        //      movaps  xmm6, xmm1                  0F 28 F1
        //      call    getAnalogInputAxes          E8 ?? ?? ?? ??
        // ->#  movss   xmm0, dword ptr [rsp+64h]   F3 0F 10 44 24 64
        //   #* lea     edx, [rbx+4]                8D 53 04
        //   #  movss   xmm2, cs:dword_140805D90    F3 0F 10 15 ?? ?? ?? ??
        //    * lea     ebp, [rbx+2]                8D 6B 02
        //      comiss  xmm0, xmm2                  0F 2F C2
        //      jbe     short loc_14040C516         76 0B
        //      inc     dword ptr [rdi+0F18h]       FF 87 18 0F 00 00
        //      movzx   edx, bx                     0F B7 D3
        //      jmp     short loc_14040C554         EB 3E
        const auto inject = InjectJumpIntoCode<17, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jSkip, jScrollUp;

        WriteInstruction24(codespace, 0x8d5304);            // lea edx, [rbx+4]
        WriteInstruction24(codespace, 0x8d6b02);            // lea ebp, [rbx+2]

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrInputHandlerPtr));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        WriteInstruction56(codespace, 0x488b8990120000);    // mov rcx, [rcx+1290h]
        WriteInstruction48(codespace, 0x8b816c010000);      // mov eax, dword ptr [rcx+16Ch]
        WriteInstruction16(codespace, 0x85c0);              // test eax, eax
        jSkip.WriteJump(codespace, JC::JZ);

        WriteInstruction56(codespace, 0x488b8f10100000);    // mov rcx, [rdi+1010h]
        jScrollUp.WriteJump(codespace, JC::JNS);

        // Disable circular scrolling. See sub_14040D740
        //     current index:   word ptr [rcx+2DAh]
        //     last index:      word ptr [rcx+2B0h] - word ptr [rcx+2D8h]

        // SCROLL DOWN
        WriteInstruction64(codespace, 0x440fbf81b0020000);  // movsx r8d, word ptr [rcx+2B0h]
        WriteInstruction56(codespace, 0x0fbf81d8020000);    // movsx eax, word ptr [rcx+2D8h]
        WriteInstruction24(codespace, 0x4129c0);            // sub r8d, eax
        WriteInstruction56(codespace, 0x0fbf81da020000);    // movsx eax, word ptr [rcx+2DAh]
        WriteInstruction24(codespace, 0x4439c0);            // cmp eax, r8d
        jSkip.WriteJump(codespace, JC::JGE);
        WriteInstruction48(codespace, 0xff87200f0000);      // inc dword ptr [rdi+0F20h]
        WriteInstruction24(codespace, 0x8d5302);            // lea edx, [rbx+2]
        jSkip.WriteJump(codespace, JC::JMP);

        // SCROLL UP
        jScrollUp.SetTarget(codespace);
        WriteInstruction64(codespace, 0x6683b9da02000000);  // cmp word ptr [rcx+2DAh], 0
        jSkip.WriteJump(codespace, JC::JLE);
        WriteInstruction48(codespace, 0xff87180f0000);      // inc dword ptr [rdi+0F18h]
        WriteInstruction24(codespace, 0x0fb7d3);            // movzx edx, bx

        jSkip.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addJmpSkip);
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // zoom in equipment and costumes menus
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140219663, .En107 = 0x14021F853});
        char* const addressSkipPos =
            GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14021970D, .En107 = 0x14021F8FD}); // loc_14021F8FD

        const char* const addrDeltaScaleFactor = codespace;
        HyoutaUtils::MemWrite::WriteAdvUInt32(codespace, std::bit_cast<uint32_t>(800.0f));

        // Inject pos:
        //      movss   xmm10, dword ptr [rsp+118h]     F3 44 0F 10 94 24 18 01 00 00
        // ->#  mov     rcx, cs:qword_140C53290         48 8B 0D ?? ?? ?? ??
        //   #  xor     r8d, r8d                        45 33 C0
        //   #  mov     r9b, 1                          41 B1 01
        //      lea     edx, [r8+6]                     41 8D 50 06
        //      call    isButtonPressed                 E8 ?? ?? ?? ??
        //      test    al, al                          84 C0
        //      jz      short loc_14021F8A3             74 36
        //      movss   xmm0, dword ptr [rbx+3BCh]      F3 0F 10 83 BC 03 00 00
        //      ...
        //      jmp     short loc_14021F8FD
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jmpBack;

        Emit_MOV_R64_IMM64(codespace, R64::RDX, std::bit_cast<uint64_t>(addrInputHandlerPtr));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RDX, R64::RDX);

        WriteInstruction56(codespace, 0x488b8a90120000);    // mov rcx, [rdx+1290h]
        WriteInstruction48(codespace, 0x8b816c010000);      // mov eax, dword ptr [rcx+16Ch]
        WriteInstruction16(codespace, 0x85c0);              // test eax, eax
        jmpBack.WriteJump(codespace, JC::JZ);

        Emit_MOVD_XMM_R32(codespace, XMM::XMM0, R32::EAX);
        WriteInstruction24(codespace, 0x0f5bc0);            // cvtdq2ps xmm0, xmm0

        // CurrentZoom = CurrentZoom - delta / k
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrDeltaScaleFactor));
        Emit_DIVSS_XMM_DwordPtrR64(codespace, XMM::XMM0, R64::RCX);
        Emit_MOVSS_XMM_DwordPtrR64(codespace, XMM::XMM2, R64::RBX, 0x3c8);
        Emit_SUBSS_XMM_XMM(codespace, XMM::XMM2, XMM::XMM0);

        WriteInstruction24(codespace, 0x40b601);            // mov sil, 1
        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addressSkipPos));
        Emit_JMP_R64(codespace, R64::RAX);

        jmpBack.SetTarget(codespace);
        Emit_MOV_R64_R64(codespace, R64::RCX, R64::RDX);
        std::memcpy(codespace, inject.OverwrittenInstructions.data() + 7, 6);
        codespace += 6;

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3