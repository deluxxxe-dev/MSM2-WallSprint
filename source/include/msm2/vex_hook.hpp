// M21ip-r1: MinHook's length decoder does not read VEX instructions, so a function that starts with "mov rax, rsp; vmovss [rax + d8], xmmN" (8 bytes, no relative address) cannot
// be hooked with it. This builds the bytes for that one start; the caller allocates the block near the function and swaps the first 8 bytes in one write. Pure, unit tested.
#pragma once
#include <cstdint>
#include <cstring>
namespace ws::vex {
inline constexpr unsigned kHead = 8, kBlock = 48;
inline bool known(const unsigned char* c) { return c[0] == 0x48 && c[1] == 0x8B && c[2] == 0xC4 && c[3] == 0xC5 && c[4] == 0xFA && c[5] == 0x11 && (c[6] & 0xC7) == 0x40; }   // [rax + disp8]
// block: 0 = the function's own start and a jump back to it + 8, 24 = a jump to the detour. patch: the function's new first 8 bytes
inline bool build(const unsigned char* head, std::uint64_t target, std::uint64_t block, std::uint64_t detour, unsigned char* out, unsigned char* patch) {
  if (!known(head) || (target & 7)) return false;
  const std::int64_t rel = std::int64_t(block + 24) - std::int64_t(target + 5); if (rel > 0x7FFFFFFFll || rel < -0x80000000ll) return false;
  const unsigned char jmp[6] = {0xFF, 0x25, 0, 0, 0, 0}; const std::uint64_t back = target + kHead; const std::int32_t r = std::int32_t(rel);
  std::memset(out, 0xCC, kBlock); std::memcpy(out, head, kHead); std::memcpy(out + 8, jmp, 6); std::memcpy(out + 14, &back, 8); std::memcpy(out + 24, jmp, 6); std::memcpy(out + 30, &detour, 8);
  patch[0] = 0xE9; std::memcpy(patch + 1, &r, 4); patch[5] = patch[6] = patch[7] = 0x90; return true; }
}
