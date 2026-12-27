# Battle Blitz editions, hidden content and ports

**I found ten playable fighters in the inspected English package.** Slade appears in the ending. I found no eleventh control class, combat cast or unlock slot for Slade, Red X, Terra or Blackfire. This conclusion covers one identified package. An early playable release, a test build and a fan addition are different kinds of evidence.

## Original editions

[This Is Pop's portfolio](https://thisispop.com/) lists the game with three video links. The portfolio groups it with Cartoon Network Flash games. The movie in the supplied game is a Director file and the [preservation catalog](https://flashpointarchive.org/view?id=d3066d95-68d8-4221-ade5-56d25dd13b53) identifies Shockwave. A Flash site around a Director game can account for both descriptions. Video links alone cannot distinguish the builds.

| Evidence | What it establishes | Remaining question |
| --- | --- | --- |
| [The One Club's 2004 award record](https://www.oneclub.org/awards/theoneshow/-award/2829/teen-titans-battle-blitz/) | The Silver Pencil entry credits Pop & Co. in New York for Cartoon Network, entry `04048N`. The launch link points to `popandco.com/archive/titans`. | The [archived launch page](https://web.archive.org/web/20041102091202/http://popandco.com/archive/titans/) embeds `battleblitz.dcr`. The archive ties that filename to the English movie but cannot show which revision the judges saw. |
| [Flashpoint catalog](https://flashpointarchive.org/view?id=d3066d95-68d8-4221-ade5-56d25dd13b53) | The English entry uses `battleblitz.dcr`. Its Brazilian Standard entry uses `battle_blitz/game.dcr` with the Titans playable. Brazilian Villains Edition uses `battle_blitz_ve/game.dcr` and offers either side. | The catalog suggests an earlier English counterpart to Standard. I have no matching English file or build ID. The two Brazilian movies have not been tested with this port. |
| [Player recollection, part one](https://giantbomb.com/users/5128/articles/matty-memoirs-teen-titans-battle-blitz-part-1) and [part two](https://giantbomb.com/users/5128/articles/matty-memoirs-teen-titans-battle-blitz-part-2) | The writer remembers initially playing only Robin against four opponents and later gaining Raven and Plasmus, then the rest of the lineup. | This could reflect staged releases or availability settings. A recollection cannot identify the executable. |
| Local selection code | The selection screen reads ten future-date member slots. The constructor fills each with member zero. Availability, unlocks and victories use separate tables. | Empty date slots fit a staged release. They do not identify any extra character, date or prototype. |

Within that Flashpoint entry, the additional application IDs are `901a1a72-3806-46f5-b52e-a3187187846b` for Standard (*Batalha Relâmpago*) and `68716d98-c779-4100-b8da-c35ae1714869` for *Edição Vilões*. Those IDs identify launch configurations. The English game's entry lists 6 June 2003. The supplied ZIP records 30 August 2024 for the game movie and 9 September 2004 for the Projector executable. Neither ZIP timestamp dates the underlying game revision.

The **best remaining lead** is a side-by-side comparison of the Standard and Villains movies in each language, followed by a search for an independently dated earlier English movie with matching selection logic. Compare script handlers, member identifiers, availability tables and portraits before assuming a translated filename represents a different game. No verified public prototype turned up in this search.

## Dated archive evidence

I found **five distinct main movies** with repeatable fingerprints. One matches the local English movie. The other four appear in paired Brazilian Portuguese and Latin American Spanish pages. Each pair has an earlier Standard page and a later Villains page. The rows are ordered by the original server's **last modification time**. That time does not establish a release date. The archive dates show when a copy was captured.

| Local identifier | Archived launch page | Movie capture (UTC) | Original Last-Modified (UTC) | Bytes | CDX digest |
| --- | --- | --- | --- | ---: | --- |
| `es-419-standard` | [Mexico, Batalla Titánica](https://web.archive.org/web/20031015045147/http://www.cartoonnetwork.com.mx/play/battle_blitz/index.html) | 2003-10-15 22:24:42 | 2003-10-14 15:06:35 | 1,972,364 | `LIYQ7NV4AYAVEIHBP2QSHV5LUOPVQLDO` |
| `pt-br-standard` | [Brazil, Batalha Relâmpago](https://web.archive.org/web/20031015043434/http://www.cartoonnetwork.com.br/play/battle_blitz/index.html) | 2003-10-15 22:17:26 | 2003-10-14 15:58:46 | 1,977,039 | `QXILUE5UWHLAOXKM5GR5WN7A6Z3OXP6K` |
| `en` | [Cartoon Network US](https://web.archive.org/web/20040804012756/http://www.cartoonnetwork.com/games/action/teentitans/battleblitz/index.html) | 2004-08-04 07:15:21 | 2003-12-02 20:31:20 | 2,194,924 | `RB3BHT2J4HYF7RAXEPZO3HP3EHB4FUUO` |
| `pt-br-villains` | [Brazil, Edição Vilões](https://web.archive.org/web/20040701204639/http://www.cartoonnetwork.com.br/play/battle_blitz_ve/index.html) | 2004-07-02 03:43:07 | 2004-07-01 17:15:30 | 2,581,542 | `HNQZ5G7EXASPH4GWNCKRUZSTNJMTDJSD` |
| `es-419-villains` | [Mexico, Edición Villanos](https://web.archive.org/web/20040701173138/http://cartoonnetwork.com.mx/play/battle_blitz_ve/index.html) | 2004-07-02 03:45:26 | 2004-07-01 17:15:38 | 2,584,355 | `X4WOX4KLXQCEDVULBAJ2XBVC6U6HRD37` |

The rows combine the archived page's embed name, the [US](https://web.archive.org/cdx/search/cdx?url=www.cartoonnetwork.com/games/action/teentitans/battleblitz/battleblitz.dcr&output=json&filter=statuscode:200), [Brazilian](https://web.archive.org/cdx/search/cdx?url=www.cartoonnetwork.com.br/play/battle_blitz%2A&output=json&filter=statuscode:200) and [Mexican](https://web.archive.org/cdx/search/cdx?url=www.cartoonnetwork.com.mx/play/battle_blitz%2A&output=json&filter=statuscode:200) Wayback CDX indexes, and the original server headers preserved with each listed movie. CDX reports a base32-encoded SHA-1 of the payload. The size column uses `X-Archive-Orig-Content-Length`. The CDX `length` field instead describes storage in the archive. The Latin American pages embed `game.dcr` at 600×420. The English page embeds `battleblitz.dcr` at 600×400. Embed dimensions alone cannot establish the movie's internal stage size.

* **Same English movie across sites.** The US digest also appears on [Pop & Co.](https://web.archive.org/cdx/search/cdx?url=popandco.com/archive/titans/battleblitz.dcr&output=json&filter=statuscode:200) on 7 August 2004 and [This Is Pop](https://web.archive.org/cdx/search/cdx?url=thisispop.com/archive/titans/battleblitz.dcr&output=json&filter=statuscode:200) on 18 May 2015. Their servers report different modification dates. The digest and byte count agree with the local `game.dcr` in each case. On 20 January 2017, [This Is Pop's directory](https://web.archive.org/cdx/search/cdx?url=thisispop.com/archive/titans/%2A&output=json&filter=statuscode:200) also yielded the same eleven `empty_*.cct` digests as the local package. Those are placeholders. A complete set of playable casts cannot be inferred from them. [The ZIP's catalog record](https://archive.org/metadata/ttbattleblitz) lists the same 12,624,384 bytes and SHA-1 as the supplied archive.
* **Same Spanish pair across countries.** The two Mexican movie digests recur in [Argentina](https://web.archive.org/cdx/search/cdx?url=www.cartoonnetwork.com.ar/play/battle_blitz%2A&output=json&filter=statuscode:200), [Chile](https://web.archive.org/cdx/search/cdx?url=www.cartoonnetwork.cl/play/battle_blitz%2A&output=json&filter=statuscode:200) and [Venezuela](https://web.archive.org/cdx/search/cdx?url=www.cartoonnetwork.com.ve/play/battle_blitz%2A&output=json&filter=statuscode:200). Counting every domain as another build would overstate the evidence.
* **Two incomplete captures.** The [US CDX index for October 2007](https://web.archive.org/cdx/search/cdx?url=www.cartoonnetwork.com/games/action/teentitans/battleblitz/battleblitz.dcr&from=200710&to=200710&output=json&filter=statuscode:200) includes two unusually short records. Each digest matches the beginning of the supplied English movie at a specific length. The 16, 21 and 29 October digests match the full movie. This strongly supports interrupted captures. I count all five October records under one English edition.
* **Other filenames.** A [separate 2023 archive entry](https://archive.org/metadata/teen-titans-battle-blitz-game) lists a 165,572-byte `internal.swf` and screenshots. It provides no Director movie to compare. An [Italian listing](https://www.flashgames.it/battleblitz.html) points to a `game.swf` whose server reports 21,293 bytes. Its role remains unverified.
* **Limits.** I inspected the page markup, index rows and headers for the four regional variants. I did not load their game data or establish that they work in this player. The supported install still requires the complete English file set. Differences in language, site integration and available sides can change a movie without adding a fighter.

### Check the two incomplete US records

| Capture (UTC) | CDX storage length | Matching English prefix in bytes | CDX digest |
| --- | ---: | ---: | --- |
| 2007-10-13 16:49:05 | 426,153 | 430,700 | `5FQ7V6XBJSDJLN6HYHZLL2MVVTFACP5V` |
| 2007-10-23 19:30:48 | 198,800 | 200,020 | `PYXROZOLMU5AUE6ENA6B25TKMAJ2P4IT` |

I measured the prefix lengths on the local movie and checked the digests independently with Python and OpenSSL. The comparison uses the index. A request to replay a short record can redirect to a different date. With a local copy of the full English movie, the following commands reproduce both rows and the full-file control.

```sh
for n in 430700 200020 2194924; do
    head -c "$n" "$MOVIE" | openssl dgst -sha1 -binary | base32
done
```

### Identify a local copy offline

With Python 3.9 or later, run this from the source tree or either unpacked desktop release. It can read a ZIP, game folder or individual Director file, including a renamed movie. No compiler, network connection or original executable is needed.

```sh
python3 tools/inspect_edition.py --identify "$GAME_ZIP"
python3 tools/inspect_edition.py --identify "$GAME_ZIP" --compare "$OTHER_PACKAGE"
```

Look at `files[].archive_match`. The full English movie also reports `matching_prefixes` for the two October records. A copy cut at either exact length with the matching digest reports `incomplete_capture` and leaves `archive_match` null. A match requires the byte count and CDX digest to agree. A null value on a cast or wrapper is normal. A null value on the main movie could reflect an unknown revision, a modified copy or a damaged file. The local comparison uses SHA-256. A main movie match says nothing about the presence or completeness of its external casts.

## What is in the supplied package

The reference ZIP has SHA-256 `ffdbd456c2cd38977202e910658f89bb8e3bbd37e0df67c374046346214ef15e`. Its `game.dcr` has SHA-256 `15bb6555ad3fe958cc227fdb9a6c174cd5ea8f28be1dc8aa132bd2a9ef1f1e40`. The runtime's content ID is `3e7c90520298a32c458860a784ac9a7a9d752367`.

* All 5,131 indexed chunks across 24 Director files were readable. The runtime loads 2,419 cast members including 1,729 bitmaps, 374 scripts and 1,812 handlers. Each of the ten fighters has a keyboard adapter and an AI class. Mirror play and human control of the other seat are possible by reusing the adapters.
* Three independent sets of bitmaps agree with that count. I found ten selection figures (`figure_still_*`), ten controls overlays and ten color `*_vs.name` banners. The existing `versus_screen` cast supplies matchup cards and loading art. Its presence alone says nothing about a second human input path.
* The `cartoon_network_enhancements` cast still has an Orbit screen and Billboard, Launch Orbit and Play-Game scripts. These are site integration materials. The eleven `empty_*.cct` files correspond to the ten standard fighters and their shared cast.
* The movie contains 379 `Lscr` records. The five outside the loaded set (10045, 10047, 10061, 10102, 10304) each have zero handlers. The separate `gamewrapper.dir` adds one script with an `exitFrame` handler referencing `game.dcr`. Counting that wrapper alongside the active movie explains how one might count 375 scripts.
* Four chunks mention Slade. One is the initial load segment and three are cast records. All three belong to `win_screen` (cast 12). Member 2 is `slade_palette`. Members 56 and 57 are `slade_color` and `slade_fader`, both 452 × 291. Visual inspection confirms ending art.
* A case-insensitive search of the decoded chunks found no name hit for Red X, Blackfire, Terra, Deathstroke, Speedy, Kid Flash, Aqualad, Bumblebee, Brother Blood, Mad Mod or Cheshire. The search accepts spaces, hyphens or underscores between words. It checks single-byte text and both UTF-16 byte orders. Faces in unnamed artwork and names assembled during execution can escape a text search.
* Debug utilities for assets and class definitions remain. `Debug_BypassMenus` sets up Mammoth versus Robin. A script being present does not demonstrate that a player can invoke it. Gizmo's air punch has both a fighter definition and input handling.

## Hidden keyboard sequences

These are built into the supplied movie. The tests send actual key presses through the native input path with a 100 ms interval. Type the letters in succession, with less than a quarter second between presses. These checks use a fresh solo game. Versus accepts its own limited action set.

| Where | Type | Observed result |
| --- | --- | --- |
| Fighter selection | `OPENALL` | The selected fighter's opponent mask changes from `1000010000` to `1111111111`. The playable roster stays at ten. |
| Fighter selection | `SPEEDYWIN` | The first Titan's victory row changes to `0000011111`. All five villain slots count as defeated. |
| Fight | `STANDSTILL` | Toggles the computer opponent. |
| Fight | `SHOWFPS` | Toggles the frame counter. The P in this code also toggles pause. |
| Fight | `THERECANBEONLYONE` | Sets natural defense to 100 on the first activation. |
| Fight | `GOTITANS` | Sets the villain to 100 health. |
| Fight | `GOVILLAINS` | Sets the Titan to 100 health. |

`EATIT` is constructed on the selection screen. I found no call that checks it. Sending the letters left the initial unlock row unchanged. The keyboard P previously activated a menu button in the native player, eating part of both selection commands. The player now forwards P on the original menus.

## Independent projects

* [kodycode's browser port](https://github.com/kodycode/tt-battle-blitz-port) translates the game into TypeScript and HTML5 Canvas. Its authors report 24 comparison scenarios. The original projector measurements and a comparison between ports should be counted separately.
* [BigFive Studios' MSX V9968 port](https://bigfivestudios.itch.io/teen-titans-battle-blitz-msx) advertises ten fighters, five arenas, both Slade endings and local two-player Versus. The project page lists v1.0 and v1.1. The [v1.1 release notes](https://bigfivestudios.itch.io/teen-titans-battle-blitz-msx/devlog/1907639/update-v11-full-tiny9968-wondertang-trinity-msx-turbo-r-fs-a1gtst-hardware-compatibility) describe additional cartridge and MSX turbo R support. I have not run either version.
* [Battle Blitz Redux](https://mugenfreeforall.com/topic/33530-teen-titans-battle-blitz-redux/) was a M.U.G.E.N. fan project announced by TheJMan on 9 August 2017. The author showed work on Robin and proposed Red X or Blackfire. I could not verify a finished build or playable guest from that thread. The proposal is independent of the 2003 roster.
* [none24smu's extraction tools](https://github.com/none24smu/Teen-Titans-Battle-Blitz-Recomp) describe 375 Lingo scripts and a separate Flash site hub. This is preservation tooling. The hub is separate from the Shockwave fighting game.

A [Japanese browser listing](https://online.bestfreegame.com/playgame-49.php) embeds a [YaksGames frame](https://yaksgames.com/iframe/teen-titans-battle-blitz/G99022ACF4) that points to `one-on-one/uk/oneonone-281218-en/index.html`. The title on the listing is insufficient evidence of another Battle Blitz port.

[DirPlayer's compatibility report](https://github.com/igorlira/dirplayer-rs/issues/257) uses the same Flashpoint identifier and describes a failure to pass the initial screen. It documents an attempt at running the archived game through a general purpose player. It gives no evidence of a different movie.

The four [Versus additions](versus.md#guest-fighters) in this port use new poses and effects based on reference illustrations provided for the project. None of the above fan projects supplied their art.

## Reproduce the inventory

From the source root on Linux, select a local output directory outside the checkout. The inspection tool reads Director data and emits counts and hashes. It never launches the bundled projector. Keep the report local if its filenames identify private material.

```sh
out=/tmp/obb-editions
make BUILD_DIR="$out" edition-probe "$out/bb_player_tests"
python3 tools/inspect_edition.py --probe "$out/bb_edition_probe" "$GAME_ZIP"
"$out/bb_player_tests" "$GAME_ZIP"

# Optional second copy or edition
python3 tools/inspect_edition.py --probe "$out/bb_edition_probe" "$GAME_ZIP" --compare "$OTHER_PACKAGE"
```

Each input can be a ZIP, a directory or an individual Director file. The comparison first pairs identical names and SHA-256 values, then looks for exact files under other names and changed files with distinct, matching basenames. `same_director_bytes` compares the complete collection of Director payloads, including duplicates. The ZIP container, projector, DLLs and folder layout are outside that comparison.

As a control I compared the supplied ZIP with the 13-file installation made from it. All 12 retained Director files matched by hash, ten with a case change. The installed folder omits the wrapper and eleven empty placeholders. All measured loaded counts agreed. I repeated the comparison after renaming the movie to `BattleBlitz.dcr`. The loader produced the same content ID, member inventory and script counts. Setup accepts either name and rejects a folder or ZIP containing both. One package can therefore have a different file inventory even when the active game data is identical.

The `loaded` section requires a package that the current loader recognizes. A matching SHA-256 identifies a file. A differing digest alone does not establish a new playable revision. The live keyboard test expects the English reference package. The measurements above are local runtime evidence. No new original-projector capture was made for the cheats.
