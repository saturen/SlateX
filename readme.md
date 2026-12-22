# SlateX

The future we deserve.

SlateX is a Roblox-like multiplayer engine written in C++17. One instance tree (DataModel), reflection-driven properties, Lua scripting, Bullet physics, replication over GameNetworkingSockets, and a place editor. The game client and the dedicated server are separate executables built from the same engine libraries.

## Components

| Target | What it is |
|---|---|
| `Client` | game client: SDL2 window, renderer, join flow |
| `SXS` | dedicated server, headless |
| `Workshop` | place editor |
| `Bootstrapper` | self explanatory |
| `Runtime` | LuaVM and the host/connect facade both executables share |
| `Engine` | FemkaDM (instance tree), Reflection, Serialization, Physics, Scripting, JoinScript, Crypt (ed25519) |
| `Rendering` | GLES3 renderer (SDL2 + ANGLE on Windows), ImGui layer, camera controllers |
| `Network` | replication over GameNetworkingSockets, shared signals and events |

## Formats

- `.slpxlx` - XML place, the default save format. Readable, diffable.
- `.slpx` - binary place, built from the same property blobs the replicator sends.
- `.slpmlx` - a single instance subtree (a Model, a rig). Loading one spawns a fresh copy, so the same saved rig can be instanced repeatedly.

Workshop saves to `.slpxlx` by default and opens both place formats. Loading a place merges into the existing default services instead of duplicating them.

## Building

You need CMake 3.16+, a C++17 compiler (MSVC or GCC/Clang), and vcpkg with `VCPKG_ROOT` set.

```
build-windows.bat                 # debug
build-windows.bat release         # release
build-windows.bat release clean
```

Or through the CMake preset:

```
cmake --preset default
cmake --build build
```

Dependencies come from `vcpkg.json` on the first configure: SDL2, SDL2_ttf, ANGLE (Windows), imgui (docking-experimental), Lua 5.5 + sol2, magic-enum, Bullet, GameNetworkingSockets, OpenSSL, protobuf, curl, zlib.

On Windows the renderer runs GLES3 through ANGLE, which translates to D3D11 (configurable via `AppSettings.ini`: `d3d11`, `gl`, `vulkan`, `gles`). The CMakeLists also carries a non-Windows EGL/GLESv2 branch; Windows is the path that gets tested.

## Running

```
SlateXClient.exe -j <join endpoint> -p <port> [-t <ticket>]
SXS.exe -h <host endpoint> -p <port>
SlateXWorkshop.exe
```

- The web backend that serves join endpoints is not part of this repo - you host that side yourself.
- `AppSettings.ini` (next to the exe) holds `BaseUrl`, `ContentFolder` and the ANGLE backend choice.

## History

<details>
<summary>uhmmm....old readme ig. dont touch this and youll be fine</summary>

# SlateX
#### What is SlateX?
SlateX is Roblox alike engine, with custom features and funny things.

The future we deserve.

Okay guys.
Im not gonna give you the webserver.
do it by yourself, bakas!!--hmph.

#### building
u need vcpkg
u need uhh

- either G++/GCC
- either MSVC **(I FUCKING HATE IT)**

#### P.S.
fuck you microslop
I FUCKING HATE YOUR MSVC!!!
EVERY MSVC MUST DIE

ooooh round&round we gooooo
holdin' onto pain
driven by our egoos
feelin' untold

spinnin' our own
versions of the past
that you could never know
'cause i know

I MUST BE THE REASON WHY
YOU HAD GIVEN UP UR SMILES
AND THE HOPE INSIDE UR EYES
HAS BEEN STOLEN

I MUST BE THE REASON WHY
U WERE ABLE TO BE KIND
WISHING U A BETTER LIFE
WITHOUT ME BY YOUR SIDE - hetkliff from roblok forsaken (my first rage bait)

</details>
