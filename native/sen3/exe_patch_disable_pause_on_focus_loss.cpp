#include "exe_patch.h"

#include <cassert>

#include "x64/emitter.h"
#include "x64/inject_jump_into.h"
#include "x64/page_unprotect.h"

namespace SenLib::Sen3 {
static char IsFocusedMousePolling = 0;

void PatchDisablePauseOnFocusLoss(PatchExecData& execData) {
    HyoutaUtils::Logger& logger = *execData.Logger;
    char* textRegion = execData.TextRegion;
    GameVersion version = execData.Version;

    using namespace SenPatcher::x64;
    using JC = JumpCondition;

    char* silenceAudioIfUnfocusedPos1 = GetCodeAddressJpEn(version,
                                                           textRegion,
                                                           Addresses{.Jp106 = 0x1400f943b,
                                                                     .En106 = 0x1400f9abb,
                                                                     .Jp107 = 0x1400f943b,
                                                                     .En107 = 0x1400f9abb});
    char* silenceAudioIfUnfocusedPos2 = GetCodeAddressJpEn(version,
                                                           textRegion,
                                                           Addresses{.Jp106 = 0x1400f9474,
                                                                     .En106 = 0x1400f9af4,
                                                                     .Jp107 = 0x1400f9474,
                                                                     .En107 = 0x1400f9af4});
    char* runMainGameLoopIfUnfocusedPos = GetCodeAddressJpEn(version,
                                                             textRegion,
                                                             Addresses{.Jp106 = 0x1400f7024,
                                                                       .En106 = 0x1400f76a4,
                                                                       .Jp107 = 0x1400f7024,
                                                                       .En107 = 0x1400f76a4});
    char* skipMouseButtonsIfUnfocusedPos1 = GetCodeAddressJpEn(version,
                                                               textRegion,
                                                               Addresses{.Jp106 = 0x14012dfd2,
                                                                         .En106 = 0x140131552,
                                                                         .Jp107 = 0x14012dfd2,
                                                                         .En107 = 0x140131552});
    char* skipMouseButtonsIfUnfocusedPos2 = GetCodeAddressJpEn(version,
                                                               textRegion,
                                                               Addresses{.Jp106 = 0x141d43de0,
                                                                         .En106 = 0x141d59f80,
                                                                         .Jp107 = 0x141d43e00,
                                                                         .En107 = 0x141d59fa0});

    // don't silence audio output when unfocused
    size_t distance =
        static_cast<size_t>(silenceAudioIfUnfocusedPos2 - silenceAudioIfUnfocusedPos1);
    PageUnprotect page2(logger, silenceAudioIfUnfocusedPos1, distance);
    {
        char* tmp = silenceAudioIfUnfocusedPos1;
        BranchHelper1Byte branch;
        branch.SetTarget(silenceAudioIfUnfocusedPos2);
        branch.WriteJump(tmp, JumpCondition::JMP);

        for (size_t i = 2; i < distance; ++i) {
            *tmp++ = static_cast<char>(0xcc); // int 3
        }
    }

    // still run main game loop when unfocused
    {
        char* tmp = runMainGameLoopIfUnfocusedPos;
        PageUnprotect page(logger, tmp, 6);
        for (size_t i = 0; i < 6; ++i) {
            *tmp++ = static_cast<char>(0x90); // nop
        }
    }

    // stop updating the mouse state if unfocused + clear cached mouse deltas
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1406BE276, .En107 = 0x1406CA6C6});
        char* const addressReturnPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1406BE524, .En107 = 0x1406CA974});

        char* const addrGameState = skipMouseButtonsIfUnfocusedPos2;

        // Inject pos:
        //      push    rbx                             40 53
        //      sub     rsp, 40h                        48 83 EC 40
        // ->#  movaps  xmmword ptr [rsp+30h], xmm6     0F 29 74 24 30
        //   #  mov     rbx, rcx                        48 8B D9
        //   #  movaps  xmmword ptr [rsp+20h], xmm7     0F 29 7C 24 20
        //      call    sub_1406C1590                   E8 ?? ?? ?? ??
        //      mov     rax, [rbx+10h]                  48 8B 43 10
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RAX, codespace);

        BranchHelper1Byte jNotFocused, jFocused, jRet;

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(&IsFocusedMousePolling));
        
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addrGameState));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RCX, R64::RCX);
        WriteInstruction48(codespace, 0x8a89e01c0000);      // mov cl, byte ptr [rcx+1CE0h]
        Emit_TEST_R8_R8(codespace, R8::CL, R8::CL);
        jNotFocused.WriteJump(codespace, JC::JZ);

        // focused: if just got focus, then return; else continue
        jFocused.SetTarget(codespace);
        WriteInstruction16(codespace, 0x8a08);              // mov cl, byte ptr [rax]
        WriteInstruction24(codespace, 0xc60001);            // mov byte ptr [rax], 1
        Emit_TEST_R8_R8(codespace, R8::CL, R8::CL);
        jRet.WriteJump(codespace, JC::JZ);
        
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RCX);

        // not focused: if just lost focus, then clear deltas; return
        jNotFocused.SetTarget(codespace);
        WriteInstruction16(codespace, 0x8a08);              // mov cl, byte ptr [rax]
        WriteInstruction24(codespace, 0xc60000);            // mov byte ptr [rax], 0
        Emit_TEST_R8_R8(codespace, R8::CL, R8::CL);
        jRet.WriteJump(codespace, JC::JZ);
        WriteInstruction16(codespace, 0x31c0);              // xor eax, eax
        WriteInstruction48(codespace, 0x898364010000);      // mov dword ptr [rbx+164h], eax
        WriteInstruction48(codespace, 0x898368010000);      // mov dword ptr [rbx+168h], eax

        jRet.SetTarget(codespace);
        Emit_XOR_R64_R64(codespace, R64::RAX, R64::RAX);
        Emit_MOV_R64_IMM64(codespace, R64::RCX, std::bit_cast<uint64_t>(addressReturnPos));
        Emit_JMP_R64(codespace, R64::RCX);

        execData.Codespace = codespace;
    }

    // stop processing button presses when unfocused
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1400F8124, .En107 = 0x1400F87A4});

        char* const addrGameState = skipMouseButtonsIfUnfocusedPos2;

        // Inject pos:
        //      sub     rsp, 28h            48 83 EC 28
        // ->#  movsxd  r10, edx            4C 63 D2
        //   #  cmp     r10d, 19h           41 83 FA 19
        //   #  ja      loc_1400F8868       0F 87 ?? ?? ?? ??
        //      lea     r11, [rcx+r10*4]    4E 8D 1C 91
        //      mov     rax, r10            49 8B C2
        const auto inject = InjectJumpIntoCode<13, PaddingInstruction::Nop>(logger, addressInjectPos, R64::RAX, codespace);

        BranchHelper1Byte jRet;

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(addrGameState));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RAX, R64::RAX);
        WriteInstruction48(codespace, 0x8a80e01c0000);      // mov al, byte ptr [rax+1CE0h]
        Emit_TEST_R8_R8(codespace, R8::AL, R8::AL);
        jRet.WriteJump(codespace, JC::JZ);

        std::memcpy(codespace, inject.OverwrittenInstructions.data(), 7);
        codespace += 7;
        jRet.WriteJump(codespace, JC::JA);

        Emit_MOV_R64_IMM64(codespace, R64::RAX, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::RAX);

        jRet.SetTarget(codespace);
        Emit_XOR_R64_R64(codespace, R64::RAX, R64::RAX);
        Emit_ADD_R64_IMM32(codespace, R64::RSP, 0x28);
        Emit_RET(codespace);

        execData.Codespace = codespace;
    }

    // stop processing controller axes when unfocused
    {
        char* codespace = execData.Codespace;
        char* const addressInjectPos = GetCodeAddressJpEn(version, textRegion, Addresses{.Jp107 = 0x1406B7D6D, .En107 = 0x1406C41BD});

        char* const addrGameState = skipMouseButtonsIfUnfocusedPos2;

        // Inject pos:
        //      mov     [rsp+8], rbx                            48 89 5C 24 08
        //      movsd   xmm2, qword ptr cs:xmmword_1408EE2A0    F2 0F 10 15 ?? ?? ?? ??
        // ->#  xorps   xmm3, xmm3                              0F 57 DB
        //   #  mov     eax, r8d                                41 8B C0
        //   #  xorps   xmm1, xmm1                              0F 57 C9
        //   #  movsxd  rbx, edx                                48 63 DA
        //      mov     r11, [rcx+rax*8+80h]                    4C 8B 9C C1 80 00 00 00
        const auto inject = InjectJumpIntoCode<12>(logger, addressInjectPos, R64::RBX, codespace);

        BranchHelper1Byte jRet;

        Emit_MOV_R64_IMM64(codespace, R64::RBX, std::bit_cast<uint64_t>(addrGameState));
        Emit_MOV_R64_QwordPtrR64(codespace, R64::RBX, R64::RBX);
        WriteInstruction48(codespace, 0x8a9be01c0000);      // mov bl, byte ptr [rbx+1CE0h]
        Emit_TEST_R8_R8(codespace, R8::BL, R8::BL);
        jRet.WriteJump(codespace, JC::JZ);

        std::memcpy(codespace,
                    inject.OverwrittenInstructions.data(),
                    inject.OverwrittenInstructions.size());
        codespace += inject.OverwrittenInstructions.size();

        Emit_MOV_R64_IMM64(codespace, R64::R11, std::bit_cast<uint64_t>(inject.JumpBackAddress));
        Emit_JMP_R64(codespace, R64::R11);

        jRet.SetTarget(codespace);
        Emit_XORPS_XMM_XMM(codespace, XMM::XMM0, XMM::XMM0);
        WriteInstruction40(codespace, 0x488b5c2408);        // mov rbx, [rsp+8]
        Emit_RET(codespace);

        execData.Codespace = codespace;
    }
}
} // namespace SenLib::Sen3
