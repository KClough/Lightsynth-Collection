# ReXGlue SDK patches

Neon builds against its own copy of the ReXGlue SDK (BSD-3-Clause, github.com/rexglue/rexglue-sdk): the Galaga
Legions DX port's SDK (nightly commit bd833a2a plus that project's patches 0001-0010, see
github.com/jedeyesniv-art/Galaga-Legions-DX-PC-Recomp patches/rexglue-sdk) with the patch here on top.

| Patch | What it does | Why |
|---|---|---|
| 0011 | **Memory: function table in the heap that holds the image.** The recompiled-code function table goes right after the image in whichever guest heap contains it, aligned to that heap's page size. | The SDK always allocated it from the 64 KB-page heap at 0x80000000. System images such as the Xbox 360 dashboard load at 0x92000000, in the 4 KB-page heap at 0x90000000, so the runtime failed to start. |

Apply with `git -C Tools\rexglue-sdk-src am ..\..\patches\rexglue-sdk\0011-*.patch`, then build with
Tools\build_sdk.bat.
