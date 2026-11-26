#include "exe_patch.h"

#include <bit>
#include <utility>

#include "x64/emitter.h"
#include "x64/inject_jump_into.h"

namespace SenLib::Sen3 {
char KeyPressed = 0;

void PatchNotebookKeyBindings(PatchExecData& execData, uint64_t keyBindings) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    char* const addrGetAsyncKeyState =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1407DD7C8, .En107 = 0x1407EA7C8});
    char* const addrGameState =
        GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x141D43E00, .En107 = 0x141D59FA0});

    const std::pair<uint32_t, uint32_t> notebooks[8] = {
        {(uint32_t)((keyBindings >> 56) & 0xFF), 0u}, // main
        {(uint32_t)((keyBindings >> 48) & 0xFF), 1u}, // quest
        {(uint32_t)((keyBindings >> 40) & 0xFF), 2u}, // battle
        {(uint32_t)((keyBindings >> 32) & 0xFF), 3u}, // characters
        {(uint32_t)((keyBindings >> 24) & 0xFF), 4u}, // recipes
        {(uint32_t)((keyBindings >> 16) & 0xFF), 5u}, // fishing
        {(uint32_t)((keyBindings >> 8) & 0xFF), 6u},  // cards
        {(uint32_t)(keyBindings & 0xFF), 7u},         // books
    };

    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1402DA017, .En107 = 0x1402E18F7});
        char* const addressJmpPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1402D9ED4, .En107 = 0x1402E17B4});

        int32_t offset;
        std::memcpy(&offset, addressInjectPos + 35, 4);
        const uint64_t addrOpenNotebookSubroutine = std::bit_cast<uint64_t>(addressInjectPos + 39) + offset; // sub_1402CADC0

        // Inject pos:
        // ->#  mov     rcx, [rbx+8D8h]         48 8B 8B D8 08 00 00
        //   #  mov     edx, 7                  BA 07 00 00 00
        //      xor     r8d, r8d                45 33 C0
        //      lea     r9d, [rdx-6]            44 8D 4A FA
        //      call    sub_140310EE0           E8 ?? ?? ?? ??
        //      test    al, al                  84 C0
        //      jz      short loc_1402E1923     74 10
        //      mov     edx, r14d               41 8B D6
        //      mov     rcx, rbx                48 8B CB
        //      call    sub_1402CADC0           E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper4Byte jmpBack;

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrGameState));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        WriteInstruction48(codespace, 0x8a89e01c0000);      // mov cl, byte ptr [rcx+1CE0h]
        Emit_TEST_R8_R8(codespace, R8::CL, R8::CL);
        jmpBack.WriteJump(codespace, JC::JZ);

        for (auto& notebook : notebooks) {
            const uint32_t vk = std::get<0>(notebook);
            const uint32_t id = std::get<1>(notebook);

            if (vk != 0) {
                BranchHelper1Byte jNext;

                Emit_MOV_R64_IMM64(codespace, R64::RCX, vk);
                Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrGetAsyncKeyState));
                Emit_MOV_R64_QwordPtrR64(codespace, R64::RAX, R64::RAX);
                Emit_CALL_R64(codespace, R64::RAX);
                WriteInstruction24(codespace, 0x6685c0);    // test ax, ax
                jNext.WriteJump(codespace, JC::JNS);

                Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&KeyPressed));
                WriteInstruction24(codespace, 0x803800);    // cmp byte ptr [rax], 0
                jmpBack.WriteJump(codespace, JC::JNZ);

                WriteInstruction24(codespace, 0xc60001);    // mov byte ptr [rax], 1
                Emit_MOV_R64_IMM64(codespace, R64::RDX, id);
                Emit_MOV_R64_R64(codespace, R64::RCX, R64::RBX);
                Emit_MOV_R64_IMM64(codespace, R64::RAX, addrOpenNotebookSubroutine);
                Emit_CALL_R64(codespace, R64::RAX);

                Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressJmpPos));
                Emit_JMP_R64(codespace, R64::RCX);

                jNext.SetTarget(codespace);
            }
        }

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&KeyPressed));
        WriteInstruction24(codespace, 0xc60000);            // mov byte ptr [rax], 0

        jmpBack.SetTarget(codespace);
        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3