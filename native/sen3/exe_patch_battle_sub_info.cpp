#include "exe_patch.h"

#include <bit>

#include "x64/emitter.h"
#include "x64/inject_jump_into.h"

namespace SenLib::Sen3 {
void PatchBattleSubInfo(PatchExecData& execData, int battleSubInfoBitflag) {
    battleSubInfoBitflag &= 0xFF;
    if (battleSubInfoBitflag == 0)
        return;

    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    // BIT FLAG:
    //           .—— W: always show enemy break bars
    //           | .—— X: always show enemy HP bars
    //           | | .—— Y: always show unbalance ratings under player character portraits
    //           | | | .—— Z: always show status effects
    //           | | | |
    // .—————————+—+—+—+—.
    // | S T U V W X Y Z |
    // '—+—+—+—+—————————'
    //   | | | |       
    //   | | | '—— V: show player characters' CP bars (hold button)
    //   | | '—— U: show player characters' EP bars (hold button)
    //   | '—— T: 0
    //   '—— S: 0

    // Z: always show status effects
    // Y: always show unbalance ratings under player character portraits
    if ((battleSubInfoBitflag & 0b0000'0011) != 0) {
        char* codespace = execData.Codespace;
        char* addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140199561, .En107 = 0x14019E1C1});

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 3, 4);
        const uint64_t addrStatusEffectsBytePtr = std::bit_cast<uint64_t>(addressInjectPos + 7) + offset; // cs:byte_140C4EA81

        std::memcpy(&offset, addressInjectPos + 10, 4);
        const uint64_t addrUnbalanceBytePtr = std::bit_cast<uint64_t>(addressInjectPos + 14) + offset; // cs:byte_140C51D30

        // Inject pos:
        //      cmp     edi, [rsi+0C8h]                 3B BE C8 00 00 00
        //      jb      loc_14019E130                   0F 82 ?? ?? ?? ??
        // ->#  mov     cs:byte_140C4EA81, r15b         44 88 3D ?? ?? ?? ??
        //   #  mov     cs:byte_140C51D30, r15b         44 88 3D ?? ?? ?? ??
        //      mov     rcx, rsi                        48 8B CE
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrStatusEffectsBytePtr);
        if ((battleSubInfoBitflag & 0b0000'0001) != 0) {
            WriteInstruction24(codespace, 0xc60101); // mov byte ptr [rcx], 1
        } else {
            WriteInstruction24(codespace, 0x448839); // mov byte ptr [rcx], r15b
        }

        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrUnbalanceBytePtr);
        if ((battleSubInfoBitflag & 0b0000'0010) != 0) {
            WriteInstruction24(codespace, 0xc60101); // mov byte ptr [rcx], 1
        } else {
            WriteInstruction24(codespace, 0x448839); // mov byte ptr [rcx], r15b
        }

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // X: always show enemy HP bars
    // W: always show enemy break bars
    if ((battleSubInfoBitflag & 0b0000'1100) != 0) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x140199525, .En107 = 0x14019E185});

        int32_t offset = static_cast<int32_t>(*(addressInjectPos + 1));
        const uint64_t addrJmpLoc = std::bit_cast<uint64_t>(addressInjectPos + 2) + offset; // loc_14019E1B3

        std::memcpy(&offset, addressInjectPos + 20, 4);
        const uint64_t addrSubroutine = std::bit_cast<uint64_t>(addressInjectPos + 24) + offset; // sub_1401AAE30

        // Inject pos:
        //      test    r15b, r15b                  45 84 FF
        // ->#  jz      short loc_14019E1B3         74 2C
        //   #  mov     byte ptr [rsp+20h], 0       C6 44 24 20 00
        //   #  xor     r9d, r9d                    45 33 C9
        //   #  xor     r8d, r8d                    45 33 C0
        //      mov     rdx, rbx                    48 8B D3
        //      mov     rcx, rsi                    48 8B CE
        //      call    sub_1401AAE30               E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jSubInfoButtonPressed, jIsNotNpc;
        jSubInfoButtonPressed.WriteJump(codespace, JC::JNZ);

        // button is not pressed
        // byte ptr [rbx+360h]: Entity.IsNPC
        WriteInstruction56(codespace, 0xf6836003000001);    // test byte ptr [rbx+360h], 1
        jIsNotNpc.WriteJump(codespace, JC::JZ);

        //      always show enemy HP bars
        if ((battleSubInfoBitflag & 0b0000'0100) != 0) {
            WriteInstruction40(codespace, 0xc644242000);    // mov byte ptr [rsp+20h], 0
            WriteInstruction24(codespace, 0x4533c9);        // xor r9d, r9d
            WriteInstruction24(codespace, 0x4531c0);        // xor r8d, r8d     0: HP bar
            WriteInstruction24(codespace, 0x488bd3);        // mov rdx, rbx
            WriteInstruction24(codespace, 0x488bce);        // mov rcx, rsi
            Emit_MOV_R64_IMM64(codespace, R64::RAX, addrSubroutine);
            Emit_CALL_R64(codespace, R64::RAX);
        }

        //      always show enemy break bars
        if ((battleSubInfoBitflag & 0b0000'1000) != 0) {
            WriteInstruction40(codespace, 0xc644242000);   // mov byte ptr [rsp+20h], 0
            WriteInstruction24(codespace, 0x4533c9);       // xor r9d, r9d
            WriteInstruction24(codespace, 0x41b003);       // mov r8b, 3        3: break bar
            WriteInstruction24(codespace, 0x488bd3);       // mov rdx, rbx
            WriteInstruction24(codespace, 0x488bce);       // mov rcx, rsi
            Emit_MOV_R64_IMM64(codespace, R64::RAX, addrSubroutine);
            Emit_CALL_R64(codespace, R64::RAX);
        }

        // not an npc => skip
        jIsNotNpc.SetTarget(codespace);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, addrJmpLoc);
        Emit_JMP_R64(codespace, R64::RCX);

        // button is being held => continue with original logic
        jSubInfoButtonPressed.SetTarget(codespace);
        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data() + 2,
                    inject.OverwrittenInstructions.size() - 2);
        codespace += (inject.OverwrittenInstructions.size() - 2);

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // V: show player characters' CP bars (hold button)
    // U: show player characters' EP bars (hold button)
    if ((battleSubInfoBitflag & 0b0011'0000) != 0) {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x14019953D, .En107 = 0x14019E19D});

        int32_t offset = 0;
        std::memcpy(&offset, addressInjectPos + 18, 4);
        const uint64_t addrSubroutine = std::bit_cast<uint64_t>(addressInjectPos + 22) + offset; // sub_1401AAE30

        // Inject pos:
        //      test    r15b, r15b                  45 84 FF
        //   X  jz      short loc_14019E1B3         74 2C
        //   X  mov     byte ptr [rsp+20h], 0       C6 44 24 20 00
        //   X  xor     r9d, r9d                    45 33 C9
        //   X  xor     r8d, r8d                    45 33 C0
        //      ...
        // ->#  mov     byte ptr [rsp+20h], 0       C6 44 24 20 00
        //   #  xor     r9d, r9d                    45 33 C9
        //   #  mov     r8b, 3                      41 B0 03
        //   #  mov     rdx, rbx                    48 8B D3
        //      mov     rcx, rsi                    48 8B CE
        //      call    sub_1401AAE30               E8 ?? ?? ?? ??
        const auto inject = InjectJumpIntoCode<14, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RCX, codespace);

        BranchHelper1Byte jIsNpc;

        // byte ptr [rbx+360h]: Entity.IsNPC
        WriteInstruction56(codespace, 0xf6836003000001);    // test byte ptr [rbx+360h], 1
        jIsNpc.WriteJump(codespace, JC::JNZ);

        //      show player characters' CP bars
        if ((battleSubInfoBitflag & 0b0001'0000) != 0) {
            WriteInstruction40(codespace, 0xc644242000);    // mov byte ptr [rsp+20h], 0
            WriteInstruction24(codespace, 0x4533c9);        // xor r9d, r9d
            WriteInstruction24(codespace, 0x41b002);        // mov r8b, 2        2: CP bar
            WriteInstruction24(codespace, 0x488bd3);        // mov rdx, rbx
            WriteInstruction24(codespace, 0x488bce);        // mov rcx, rsi
            Emit_MOV_R64_IMM64(codespace, R64::RAX, addrSubroutine);
            Emit_CALL_R64(codespace, R64::RAX);
        }

        //      show player characters' EP bars
        if ((battleSubInfoBitflag & 0b0010'0000) != 0) {
            WriteInstruction40(codespace, 0xc644242000);    // mov byte ptr [rsp+20h], 0
            WriteInstruction24(codespace, 0x4533c9);        // xor r9d, r9d
            WriteInstruction24(codespace, 0x41b001);        // mov r8b, 1        1: EP bar
            WriteInstruction24(codespace, 0x488bd3);        // mov rdx, rbx
            WriteInstruction24(codespace, 0x488bce);        // mov rcx, rsi
            Emit_MOV_R64_IMM64(codespace, R64::RAX, addrSubroutine);
            Emit_CALL_R64(codespace, R64::RAX);
        }

        // npc => skip
        jIsNpc.SetTarget(codespace);
        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3