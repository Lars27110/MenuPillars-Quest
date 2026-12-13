# MenuPillars (Quest port)

Quest (Beat Saber **1.40.8**, build `7379`) port of [MenuPillars](https://github.com/Sirspam/MenuPillars) by Sirspam.
Brings back the pillars of the 1.13.2 menu environment and adds customisable lights.

Settings: **Settings > Mods > MenuPillars** (BSML settings page).

## Options (same as the PCVR version)
Enable lights, Lights Color, Lights Brightness (cap 10, raisable to 250), Use Cover Color, Visualize Audio, Rainbow Colors, Rainbow Loop Speed.

## Build
Requirements: Android NDK r27 (`ANDROID_NDK_HOME` set, or put the path in `ndkpath.txt`), `qpm`, CMake, Ninja, PowerShell.

```
qpm restore
qpm s build        # or: pwsh ./scripts/build.ps1
qpm s qmod         # builds MenuPillars.qmod
qpm s copy         # push the .so to a connected Quest
```

Dependencies (all core mods in MBF for 1.40.8): bsml, custom-types, scotland2.

## Port notes
| PCVR | Quest |
|---|---|
| Zenject installer (Location.Menu) | hook on `MainMenuViewController::DidActivate` (first activation) |
| `PillarGrabber` coroutine | polled `Addressables.LoadSceneAsync("BigMirrorEnvironment")` handle, pillars instantiated *before* the scene is unloaded |
| `TimeTweeningManager` | small tween / rainbow state machine updated from a `PillarsBehaviour : MonoBehaviour` |
| Affinity patch on `SongPreviewPlayer.CrossfadeTo` | hook on the same overload |
| `didSelectLevelEvent` / `didDeactivateEvent` | hooks on `LevelCollectionViewController` |
| SiraUtil config | beatsaber-hook config (`MenuPillars.json`) |
| FlowCoordinator + menu button | BSML settings menu |

![description](https://github.com/Lars27110/MenuPillars-Quest/blob/main/MenuPillars.jpg?raw=true)
