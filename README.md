# TrapShack T7 Client

A private Call of Duty: Black Ops III client for playing with Steam friends.
Pick a mode, press Play, invite your friends. No servers, no server browser, no
Radmin and no port forwarding: Steam makes the connection.

- Opens straight into a private Multiplayer, Zombies or Campaign lobby
- Steam friends, profile pictures and invites in the launcher
- Workshop browser and a library for custom maps and mods
- Unlock All, GobbleGums and bots
- Red and black launcher and game menus

## Download

Get **TrapShack T7 Client** from the
[latest release](https://github.com/Kronos-VII/TrapShack-T7-Client/releases/latest).

You need your own copy of Black Ops III on Steam, with Steam open and signed in.
Everyone in the party needs the same version of TrapShack.

Next: [Playing with friends](docs/PLAY-WITH-FRIENDS.md)

## Build it yourself

Install:

- [Git](https://git-scm.com/downloads)
- [Visual Studio 2022 or its Build Tools](https://visualstudio.microsoft.com/downloads/)
  with **Desktop development with C++**
- [LLVM](https://github.com/llvm/llvm-project/releases) (clang),
  [Ninja](https://github.com/ninja-build/ninja/releases) and
  [Premake 5](https://premake.github.io/download), all on your `PATH`

Then:

```bash
git clone --recurse-submodules https://github.com/Kronos-VII/TrapShack-T7-Client.git
cd TrapShack-T7-Client
build.bat
```

| Script        | What it does                                                    |
| :------------ | :-------------------------------------------------------------- |
| `build.bat`   | Builds, runs the tests and puts the program in the folder       |
| `push.bat`    | Saves your changes and uploads them to GitHub                   |
| `release.bat` | Tags the next version and publishes it as a download on GitHub  |

## More

- [GSC scripting](docs/gsc-scripting.md)
- [Lua libraries](docs/lua/libraries.md)
- [Replacing assets](docs/asset-override.md)
- [Raising asset limits](docs/asset-pool.md)

## Licence

[GNU GPL v3](LICENSE), with [notices](data/launcher/notices.html).

Not affiliated with Activision, Treyarch or Valve. Call of Duty and Black Ops are
trademarks of Activision. You need to own the game.
