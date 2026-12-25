<h1 align="center">Miami-Menu</h1>

<p align="center">
  <strong>A sandbox you control from your phone: vehicles, weapons, teleports, flying and chaos.</strong><br>
  A PS5 payload for Miami story mode &middot; <code>PPSA01547</code> or <code>PPSA38500</code>, <code>01.003.001</code>
</p>

---

> [!WARNING]
> This is an early test build and it can crash the game. **Make a manual save first, and use a spare save.** The mod saves nothing itself, but the game's autosave can store the state you are in.

| You | Weapons | Chaos and cars |
|---|---|---|
| <a href="images/phone-menu.jpg"><img src="images/phone-menu.jpg" width="260" alt="The phone menu with the You section open"></a> | <a href="images/phone-weapons.jpg"><img src="images/phone-weapons.jpg" width="260" alt="The Weapons section open"></a> | <a href="images/phone-spawn.jpg"><img src="images/phone-spawn.jpg" width="260" alt="The Chaos and Spawn cars sections open"></a> |

The menu is a web page. Every section folds shut, and the phone remembers which ones you left open.

## What it does

| Section | Buttons |
|---|---|
| **You** | God mode, Never wanted, Super jump (Square, no fall damage), Super punch cars (Circle), Super run (hold Cross), Skydive, Superman fly (hold L3) |
| **Teleport and places** | To your map waypoint, save this place and go back to it, 11 places |
| **Weapons** | Rocket launcher, Battle rifle, Machine gun, Assault rifle, Combat shotgun, Pistol, .357 revolver, Machete, Auto shotgun, Heavy MG, Heavy SMG, Drum SMG, Stun gun, Metal bat |
| **Your car** | Fix, Boost, Jump, Flying car (hold L3) |
| **Cars around you** | Push away, Pull in, Freeze |
| **Chaos** | Explode cars, NPC skydive, Car tornado, Force field |
| **Spawn cars** | 22 vehicles: cars, 4 helicopters, 4 planes, a tank, a monster truck and a dump truck. **Despawn** removes the ones this run spawned |

### Player model (optional, not in the download)

There is also a **Player model** section that turns you into other people and animals from the game: 13 people, 12 story characters, 13 animals, and a box for any model by name or hex hash, with a **Restore original player** button. It needs a list of the game's models, which is **not** in this repository, so the released `miami-menu.elf` does not have it. If you want it, you can make the list yourself (see Build) and build your own ELF: the section then appears on the page.

It makes a new person beside you, dressed, and switches to them the way [Miami-BodySwap](https://github.com/MochiKernel/Miami-BodySwap) does. The game is asked to remove the person you were when you move on or press Restore. Your story character waits where you left them, held in place and unhurt, and **Restore original player** puts you back in them.

- Jason and Lucia are refused: a second copy of a main character is not safe.
- Birds are refused: a seagull crashed the game, and their bodies work differently.
- A model the game cannot use as the player is refused with a message and changes nothing.
- Nude, sexualised and child models are left out of the list on purpose.
- Do not walk far from your story character. If the game removes them, Restore says so and you have to reload your save.
- **Making a phone call** while you are someone else crashes the game (the same as BodySwap).

## Controller

| Buttons | What happens |
|---|---|
| **L3 + D-pad Up** | Spawn the chosen vehicle in front of you |
| **L3 + D-pad Down** | Choose the next vehicle |
| **L3 + L2 + D-pad Up** | Teleport to your map waypoint |
| **R2 + L3** | Boost, while driving |
| **L2 + L3 + D-pad Down** | Despawn the vehicles this run spawned |
| **Hold L3** | Fly, once Flying car (in a car) or Superman fly (on foot) is on |

Everything else is on the phone page.

## How to use

1. Start the game and load your save.
2. Send `miami-menu.elf` (from Releases) with your payload loader. A notification says it is ready.
3. On a phone or computer on the same network, open `http://<console ip>:8890`.

Send it again each time you start the game. Closing the game removes it.

> [!NOTE]
> The page has **no PIN**: anyone on your network who knows the address can use it. Do not expose port 8890 to the internet.

With Payload Manager and its FTP server you can also send it from a computer:

```bash
PS5=<console ip> python3 -I send.py
```

`python3 -I send.py log` (with `PS5` set) prints the log, `/data/vi-lite/sandbox.log` on the console. Each step is written before it runs, so after a crash the last line shows where it stopped.

It runs next to [vi-lite](https://github.com/MochiKernel/Miami-Patch). It **cannot run in the same game session as Miami-BodySwap**: both use the same spot in the game's code.

## Known problems

- It can crash the game, most likely after a long session of spawning and pushing cars.
- Freeze only holds the cars for a moment.
- Skydive starts at 120 m: higher spots made the character hang in the air.
- NPC skydive is uneven, and the people it throws come down burning.
- Where a given weapon shows up (the wheel, or your car) can vary.
- Some places are only busy at some times of day.
- Player model (if you build it in): removing the person you were when you change model or press Restore was only lightly checked.
- Cheat-style features may affect trophies.

## Tested

PS5 firmware 13.60, game 01.003.001 (`PPSA01547`), with vi-lite loaded: each feature above was tried on the console. It also attaches to the `PPSA38500` Title ID of 01.003.001, which has the same executable, and I confirmed that too. The optional Player model was also tried with several people and animals (a horse, a chimpanzee, a tiger, bears), with Restore.

Other game versions are not supported: the payload compares the game code first and changes nothing if it differs.

## Build

```bash
./build.sh
```

Needs [ps5-payload-sdk](https://github.com/ps5-payload-dev/sdk). It writes `miami-menu.elf`.

The generated headers in `src/` are included. To regenerate them you need LLVM 18 and your own decrypted `eboot.bin`, which is not part of this repository:

```bash
python3 -I src/gen_veh.py path/to/eboot.bin
```

**Player model (optional).** Clone [OpenLeonidaLoader](https://github.com/bizkut/OpenLeonidaLoader) yourself and make the model list from its table, then build again:

```bash
python3 -I src/gen_peds.py path/to/LeonidaMenu/src/tables/decoded.c
./build.sh
```

This writes `src/peds.h`, which is ignored by git. With it the build gets the Player model section; without it the section is left out and everything else is the same. Check the licence of what you generate before you share it.

To run the whole thing against a fake game on an Apple silicon or Intel Mac:

```bash
clang -arch x86_64 -o test src/test.c && ./test
```

## Credits

- **firmanjml**: [GTA VI Web Menu](https://github.com/firmanjml/gta6-web-menu). The spawn sequence, the weapon grant, the call stub idea and the vehicle names come from it, re-mapped to 01.003.001.
- **0x6162**: [GTA VI Live Mods](https://github.com/0xOthmanGTA/GTA6-Live-Mods).
- **XeMo**: [basic-menu-src](https://github.com/insertwhatever/basic-menu-src), [its later version](https://github.com/OnlyMoisties/basic-menu-src) and the [native DB](https://github.com/OnlyMoisties/gta6-native-db).
- **bizkut**: [OpenLeonidaLoader](https://github.com/bizkut/OpenLeonidaLoader). The way a person is made and switched to, and the model list (used only by the optional Player model; its list is not included here).
- **ZiZc3**: [VI-Patch](https://github.com/ZiZc3/VI-Patch), source of the process access code.
- **John Törnblom** and contributors: ps5-payload-sdk.

## License

Give credit, keep it open source in a public repository, and do not sell it. See [LICENSE](LICENSE).

An unofficial fan project, not affiliated with or endorsed by Rockstar Games, Take-Two Interactive or Sony Interactive Entertainment. It contains no game files. Story mode only.
