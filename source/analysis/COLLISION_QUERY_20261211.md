# Collision queries (rays) of the game

Evidence: static analysis of the local `Spider-Man2.exe` (2026-12-11). Derived facts only. Used by `include/msm2/surface_rays.hpp`.
Runtime (2026-12-11, VERIFIED-RUNTIME): `WS_RAYS event=raw` hits match the walked faces (normal, position); a hit is readable after one frame (about 16 ms).

| RVA | Role |
|---|---|
| image+0xA15F5D0 | pointer to the query manager |
| 0x2C04A70 | submit a ray: (manager, u32* handle, request*, Vec3* from, Vec3* to, u8, u8 1 or 2, const char* caller name). Handle 0xFFFF = none. Takes a critical section. |
| 0x2BD2260 / 0x2BDAF10 | request constructor (request, filter preset) / destructor. Preset 0xD = the game's plain obstruction rays; they clear bit 0 of byte +0x14. |
| 0x2BDAF40 | ignore an actor: (request, actor slot). Reads the object at slot+0 and its body id at object+0x64 (VERIFIED-STATIC). That id equals the body id of a hit on the actor (VERIFIED-RUNTIME, hero 0x302f5b8, log 20261226-162417). |
| 0x28AB5E0 | (u32* handle) -> actor slot: table pointer at image+0xC2D3D90, count at image+0xC2D3DAC, 192 bytes per slot, +8 u16 generation. Handle: index 20 bits, generation 11 bits (VERIFIED-STATIC). |
| 0x2BF2E40 | (u32* handle) -> result ready (slot generation matches and slot state is 3; slots 16 bytes each at image+0xC0B21A0+8). A ray that hits nothing never gets ready (VERIFIED-RUNTIME). |
| 0x2BF2D90 | (u32* handle) -> result set: +0 hits pointer, +0xA u16 hit count |

Queries are asynchronous: submit in one frame, read in a later one.

Hit record, 64 bytes: +0 distance/fraction (sort key), +8 u32 body id (24 bits, generation in +0xB), +0xC surface normal (Vec3),
+0x18 world position (Vec3), +0x24 position in the body's space, +0x30 and later surface data (not decoded).
The roles of +0xC and +0x18 come from the transform code (the +0x18 vector is used as a point, w = 1).

The mod checks the opening bytes of every function at the start and turns rays off when one differs (`WS_RAYS event=signature_mismatch`).

Rays without an ignored actor hit the hero's own body (VERIFIED-RUNTIME, logs 2026-12-17 to 12-26): one body id per game run moves along with the hero.
