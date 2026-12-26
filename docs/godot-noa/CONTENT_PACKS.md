# Content Packs: load parts of a game when they are needed

Godot-Noa's answer to Unity's Addressables. The first download of a game stays small, content that changes
(weekly events, new characters, levels) is delivered as packs from the developer's own server, and the game
can switch to a new version without a reinstall.

Module: `modules/content_packs` (editor and runtime). Off by default: a project without a
`content_groups.tres` is exported exactly as before, and the runtime classes drop out of slim templates
when no script uses them.

## What the developer does

1. **Project > Tools > Content Packs: Edit Groups** creates `res://content_groups.tres` with a first group and
   opens it in the Inspector. Add entries (folders or files) to groups. Folder entries give every file below
   them an address (the path without `res://`, or the entry's `address` as prefix); labels can be added per entry.
2. A group has a **delivery**:
   - *Bundled*: the files stay in the main pack, the group only gives them addresses and labels.
   - *Local Pack*: an own pack in the folder `content` next to the game (Windows, Linux). On other platforms the
     files stay in the main pack and the export warns.
   - *Remote Pack*: an own pack that goes on your server.
3. Export options (per preset, "Godot Noa > Content Packs"): *Base Url* (where the game finds the packs and the catalog),
   *Signing Key File*, *Backup Key File*, *Sign With*, *Withdrawn Keys* (all optional), *Allow Code In Packs* (off).
4. Export as usual. Next to the game you get:
   - `content/` (local packs, `catalog.json`, `catalog.json.sig`): ship it with the game.
   - `<name>.content-server/` (remote packs, `catalog.json`, `catalog.json.sig`): upload its contents to the
     Base Url. For a weekly update, export again and upload the new folder; **we upload nothing**.
   - `<name>.content-report.txt`: what is in which pack, files that more than one pack needs, warnings.
   - **Project > Tools > Content Packs: Analyze** shows the same report without exporting.

## What the game does

```gdscript
var op = ContentPacks.load_asset("levels/level1.tscn")   # downloads the pack if it is not there
await op.completed                                         # always await right after the call
if op.succeeded():
    add_child(op.result.instantiate())
op.release()                                               # gives it back; the last release frees the resource
```

- `instantiate(address, parent)`, `download(address_or_label)`, `get_download_size(...)`, `is_available(...)`,
  `get_addresses(label)`, `get_group_info(group)`, `clear_cache()`; signal `download_progress`.
- Downloads resume after a lost connection or a restart (HTTP Range), follow redirects, try again four times.
- **ContentDownloadScreen** (node): a ready-made screen. Set `keys`, connect `finished`, call `start()`. It checks for a
  newer content list, loads what changed, switches over, then downloads `keys`. Offline, the game goes on with what it has.
- When the game runs from the editor, all groups behave as bundled and the same calls work.

### Live updates (weekly content, gacha style)

```gdscript
var check = ContentPacks.check_catalog_update()     # asks the server, changes nothing
await check.completed
if check.result.available:
    print(check.result.download_bytes)               # for "Update 45 MB?"
    var prep = ContentPacks.prepare_update(["event"], true)   # loads in the background, switches when complete
    await prep.completed
```

`prepare_update` fetches the new signed catalog, loads (and hash-checks) the changed packs the player already has
plus what the keys need, and only then `apply_update()` switches (the running game sees the old version until then; if
anything fails, nothing changes). Stale packs are deleted afterwards. Addresses that the new catalog no longer lists
disappear; assets that are already loaded keep their old data until loaded again.

## Coming from Unity Addressables

**Import the setup.** Open the Unity project in the Godot-Noa editor (the project folder becomes the Godot project),
then use **Project > Tools > Content Packs: Import Unity Addressables**. It reads
`Assets/AddressableAssetsData` and makes a content groups file:

| Unity | Content Packs |
| --- | --- |
| Addressable group | `ContentGroup` (name made safe: letters, digits, `_`, `-`) |
| Group with a Remote load path | *Remote Pack* |
| Group with a Local load path | *Bundled* (part of the game, like Unity's local groups) |
| "Include in build" off | group left out (the report says so) |
| Entry address (also a custom one) | `ContentEntry.address` (the asset path is the default, like in Unity) |
| Folder entry | folder entry: every file below gets an address |
| Labels | labels |

The import never overwrites your own groups: if `content_groups.tres` exists, it writes
`content_groups_from_unity.tres` next to it. The report lists what was taken over and what was skipped (assets that are
not in the project). From scripts: `ContentUnityImport.import_addressables(save_path, overwrite)`.
**Unity's asset bundles are not read** (a Unity bundle holds Unity's own serialized data): the packs are built again
from the project files at export. Needs the project to have its `.meta` files (the Unity import keeps them).

**Calls you know.** The names are our own, the ideas are the same:

| Unity (`Addressables.`) | Content Packs (`ContentPacks.`) |
| --- | --- |
| `LoadAssetAsync(key)` | `load_asset(key)`; `await op.completed`, then `op.result` |
| `InstantiateAsync(key)` | `instantiate(key)` |
| `Release(handle)` / `ReleaseInstance` | `release(op)` or `op.release()` (reference counted) |
| `GetDownloadSizeAsync(key)` | `get_download_size(key)` |
| `DownloadDependenciesAsync(key)` | `download(key)` (progress through `get_progress()` and `download_progress`) |
| `LoadResourceLocationsAsync(label)` | `get_addresses(label)` |
| `CheckForCatalogUpdates()` | `check_catalog_update()` |
| `UpdateCatalogs()` | `prepare_update()` then `apply_update()` |
| `ClearDependencyCacheAsync` | `clear_cache()` |
| `AsyncOperationHandle` | `ContentOperation` (`status`, `progress`, `result`, `completed`) |

Differences to know: a catalog update is switched in one step after everything is verified; a pack that does not match
its hash or the catalog signature is never mounted; scripts are not downloaded (see Safety).

## Safety

- A pack is mounted only if its SHA-256 hash is the one in the catalog (local packs too; a pack checked once on
  this device is not hashed again while size and date are unchanged).
- A catalog from a server is used only if the RSA signature (SHA-256) matches one of the public keys inside the game. A
  catalog that is older than the one in use is refused (replay).
- **Two signing keys.** The first export makes a main key and a backup key
  (`<editor data>/content_packs/<project>/signing_key.pem` and `signing_key_backup.pem`, or the files you choose in
  *Signing Key File* / *Backup Key File*). Both public halves go into the game; a catalog signed by either is
  accepted. The editor tells you when it makes the keys and offers to save a copy (also under
  **Project > Tools > Content Packs: Save Key Copy**). **Keep a copy of both, and the backup key in a different place
  than the main key** (for example on a USB stick), never in the project: games that were published with these keys
  accept only content signed by them. The backup file may hold only the public key if the private half lives
  somewhere you do not want it on this PC; then you cannot sign with it from here.
- **If the main key is lost or leaked:** set *Sign With* to *Backup Key* and list the fingerprint of the main key
  (it is in the export report, 16 digits are enough; several are separated by commas) under *Withdrawn Keys*. Export
  and upload the update. A game that loads this catalog remembers the withdrawal and refuses everything signed with
  the withdrawn key from then on, also when it comes from an older cache. Be honest about the limit: until a player's
  game has loaded that update, a leaked key can still be used against that player, so replace a leaked key quickly.
  After that, ship a new game version with a new pair of keys. The export refuses to sign with a key that is in the
  withdrawn list.
- **https:** downloads use Godot's TLS. On Android the game checks certificates against the phone's own certificate
  store (like the browser does); where the system gives none, it uses the certificate bundle that is built into Godot.
  The project setting `network/tls/certificate_bundle_override` replaces both. Plain `http://` works, but Android 9 and
  newer block it for apps in many cases, so use `https://` for a real server. The editor cannot try this for you:
  nothing is uploaded, so test with a local server first.
- A downloaded pack must not change the game's code, so packs hold **no scripts or native libraries by default**:
  the export refuses a group that contains `.gd`, `.cs`, `.gdextension`, `.so`, `.dll`... A scene in a pack may use
  scripts that are in the game. Files that scripts load by a computed path can be listed in `keep_in_main_pack`.

### Store rules (checked 2026-12-26, check again before shipping)

- Google Play, *Device and Network Abuse*: an app may not download executable code (dex, JAR, .so) from a source
  other than Google Play; this does not apply to code that runs in a virtual machine or interpreter that gives
  only indirect access to the Android APIs. Game data (scenes, textures, audio) is not executable code.
  Source: <https://support.google.com/googleplay/android-developer/answer/9888379>
- Apple App Review Guidelines 2.5.2: apps may not download, install or execute code which introduces or changes
  features or functionality of the app; 4.7 allows HTML5/JavaScript mini games. Scripts in a downloaded pack
  are a risk here, data is not. Source: <https://developer.apple.com/app-store/review/guidelines/>

So the default is data only. "Allow Code In Packs" exists for desktop games and for people who accept the risk;
it is not a safe choice for Google Play or the App Store, and this document is no legal advice.

## Limits of this first version

- Android background download (continues while the game is closed) is not in it yet; downloads run while the game
  runs. Same for iOS.
- Pack files cannot be unmounted: a mounted pack stays for the session. Memory is freed by releasing the assets.
- Local packs are written next to the game on Windows and Linux only. macOS `.app` bundles, Android, iOS and Web
  keep Local groups in the main pack (Remote works everywhere with HTTP).
- References from C# code or from computed paths in scripts are not seen by the analysis: put such files into
  a group or into `keep_in_main_pack`.
- Unity's own asset bundles cannot be read; a Unity project is exported again from the Godot-Noa editor (see "Coming from Unity Addressables").
- Nothing is uploaded by the editor.

## Test

`python3 tools/godot-noa/test_content_packs.py --editor bin/godot.linuxbsd.editor.x86_64` exports a small project
(remote, local, bundled group) and runs a game against a local test server: download, resume after a cut connection,
changed pack, changed catalog, changed local pack, live update, offline use, the download screen, scripts refused.
