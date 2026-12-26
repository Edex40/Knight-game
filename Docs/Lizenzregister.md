# Lizenzregister – Kronenfall

Stand: 25.12.2026. Dieses Register listet alle Inhalte und Fremdquellen, die im Projekt verwendet oder
zu Recherchezwecken lokal gehalten werden. Es ist keine Rechtsberatung.

## 1. Eigener Projektcode

Der C++-Code unter `Source/` sowie die Konfiguration unter `Config/` wurden fuer Kronenfall neu
geschrieben. Eine Projektlizenz (z. B. MIT, Apache-2.0 oder proprietär) ist noch nicht festgelegt; bis
zur Entscheidung durch den Rechteinhaber gelten alle Rechte als vorbehalten.

## 2. Unreal Engine und Template-Inhalte

- **Unreal Engine 5.8.3** (Epic Games, Inc.) unter `E:\UE_5.8`: Nutzung und Weitergabe richten sich nach
  der Unreal Engine EULA bzw. den Bedingungen des Epic-Launcher-Kontos. Die Engine selbst liegt nicht
  im Projekt.
- **Aktivierte Engine-Plugins** (alle Teil der Engine, keine Fremd-Plugins):
  `GameplayAbilities`, `EnhancedInput`, `PythonScriptPlugin` und `EditorScriptingUtilities`
  (die letzten beiden nur fuer Editor-Targets).
- **Engine-Basisinhalte** (Laufzeitverweise, keine Kopien im Projekt):
  `/Engine/BasicShapes/Cube`, `/Engine/BasicShapes/Cylinder`, `/Engine/BasicShapes/Sphere`,
  `/Engine/BasicShapes/BasicShapeMaterial` sowie die HUD-Schriften aus `GEngine` (Roboto-Familie; im
  Engine-Paket enthalten, Apache-2.0).
- **Aus dem Third-Person-Template (TP_ThirdPerson) nach `Content/` kopiert** – Inhalte von Epic Games
  unter der Unreal Engine EULA, innerhalb eines UE-Projekts verwendbar:
  - `Content/Characters/` – Manny/Quinn-Meshes, Skelett, Materialien, Physik-Assets (SKM_Manny_Simple,
    SK_Mannequin, SKM_Quinn_Simple u. a.; der Ordner enthaelt auch nicht genutzte Template-Charaktere
    wie SKM_Hiker)
  - `Content/LevelPrototyping/` – Greybox-Materialien und -Meshes; das Spiel nutzt daraus
    `MI_PrototypeGrid_Gray`, `MI_PrototypeGrid_Gray_02`, `MI_PrototypeGrid_TopDark`
  - `Content/Variant_Combat/Anims/ABP_Manny_Combat`, `AM_ComboAttack`, `AM_ChargedAttack` – Anim-Blueprint
    und Montagen fuer Lokomotion/Angriffe (rein visuell; die Kampflogik nutzt keine Anim-Notifies)
- **Bekannte Template-Altlast:** `AM_ComboAttack` und `AM_ChargedAttack` enthalten Anim-Notify-Verweise
  auf das Template-Modul `/Script/TP_ThirdPerson`. Dieses Modul ist nicht Teil von Kronenfall; beim
  Laden erscheint eine Linker-Warnung. Die Notify-Objekte werden nicht ausgewertet und sind fuer die
  Funktion unerheblich.
- **Nicht geladen:** Marketplace-Pakete, kostenpflichtige Assets, Musik oder Fremd-Texturen (kein
  Epic-Login vorhanden). Die frueher kopierten, ungenutzten Template-Dateien `Content/Input/`
  (Input-Assets) und `Content/Variant_Combat/VFX/NS_Damage` sowie die leeren Template-Ordner
  `Content/Collections/` und `Content/Developers/` wurden entfernt.
- **Nicht mehr genutzt (Altbestand im Projekt):** `/Game/Characters/Mannequins` (Manny/Quinn),
  `ABP_Manny_Combat`, `AM_ComboAttack`, `AM_ChargedAttack` sowie die Hiker-Dateien in
  `Content/Characters/`. Held, KI-Ritter, Dorfbewohner und Fluegelgegner nutzen die unten gelisteten
  Modelle. Megascans-Schwert und die uebrigen Megascans-Inhalte unter `Content/Megascans/` beziehen sich
  auf die Quixel-/Fab-Bedingungen des Epic-Kontos und wurden nicht neu geladen.

## 2a. Hinzugefuegte Fremdassets (Open World: Held, NPCs, Fluegelgegner)

Alle Originaldateien liegen unter `SourceAssets/`. Dorfbewohner und Fluegelgegner wurden mit
`Tools/import_models.py` (GLB/FBX → Unreal) importiert, Held und Langschwert mit
`Tools/import_dark_knight.py`. Fuer CC-BY-4.0-Inhalte gelten die Attributionszeilen unten; sie muessen
bei einer Veroeffentlichung mitgefuehrt werden (z. B. in einem Credits-Bildschirm oder der
Spielbeschreibung).

| Asset | Quelle | Lizenz | Verwendung |
| --- | --- | --- | --- |
| „Dark Fantasy Knight“ v2.0.1 inkl. Longsword (`SourceAssets/dark-fantasy-knight/Character/`, `.../Weapons/`) | Bento Pack (Kontakt: pedro.bento@bentocorp.org), Bezug ueber den Download-Ordner des Nutzers | Eigene Bento-Pack-Lizenz (`Character/LICENSE.txt`, `Weapons/LICENSE.txt`): Nutzung und Aenderung in eigenen Endprodukten frei, kein Credit noetig; **Rohdateien duerfen nicht in offenen/oeffentlichen Quellbaeumen liegen**; KI-Offenlegung `Character/AI_DISCLOSURE.txt` beachten | Spielerfigur und KI-Ritter (`/Game/Characters/DarkKnight/Character/SK_Knight`), Langschwert (`/Game/Characters/DarkKnight/Weapons/SK_Knight_Longsword`), 28 Animationsclips (`/Game/Characters/DarkKnight/Animations/A_Knight_*`), 4K-Texturen als 2K-Fassungen unter `.../Textures/` |
| „Armoured Knight“ (`SourceAssets/vinish/armoured-knight.glb`) | vinish.dev – https://vinish.dev/free-3d-models/ | CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/) | Altbestand, **nicht mehr im Einsatz** (fruhere Spielerfigur; `/Game/Characters/Knight/armoured-knight/` liegt unveraendert im Content) |
| „Knights“-Paket, 7 von 12 Modellen: great-helm-knight, chain-mail-knight, plate-armour-knight, black-knight, knight-commander, knight-errant, lady-knight (`SourceAssets/vinish/knights/knights/`) | vinish.dev – https://vinish.dev/free-3d-models/knights/ | CC BY 4.0 (Lizenztext `SourceAssets/vinish/knights/knights/LICENSE.txt`, Credit-Zeilen `CREDITS.txt`) | 22 Dorfbewohner, `/Game/Characters/Knights/<name>/` |
| „Wyvern“ (`SourceAssets/vinish/wyvern.glb`) | vinish.dev – https://vinish.dev/free-3d-models/ | CC BY 4.0 (https://creativecommons.org/licenses/by/4.0/) | Fluegelgegner, `/Game/Characters/Wyvern/wyvern/` |
| „Kite Shield“ (`SourceAssets/polyhaven/kite_shield_fbx/`, `kite_shield_2k.gltf`) | Poly Haven – https://polyhaven.com/a/kite_shield | CC0 1.0 (https://creativecommons.org/publicdomain/zero/1.0/) | Schild fuer Held und NPCs ohne eingebautes Schild, `/Game/Props/KiteShield/` |
| Schwert `/Game/Megascans/3D_Assets/Sword/SM_Sword` | bereits im Projekt unter `Content/Megascans/` | Megascans-/Fab-Bedingungen (Epic) | Schwert der Dorfbewohner (der Held nutzt das Langschwert aus dem Dark-Fantasy-Knight-Paket); unveraendert uebernommen |

**Aenderungen an den CC-BY-4.0-Modellen (Pflichtangabe gemaess CC BY 4.0):** Die Modelle wurden nicht
neu gebaut, aber im Spiel technisch angepasst: Import als Skeletal Mesh mit den Original-Texturen,
Skalierung und Ausrichtung in der Actor-/Komponenten-Transformation (Drehung ±90° um die Hochachse,
Hoehenversatz, Skalierung des Wyvern), Zusammenbau des Schilds aus drei Teilen mit Skalierung 0,8,
Montage von Schwert und Schild an den Knochen, Abspielen der mitgelieferten Original-Animationen ueber
`AnimationSingleNode` in gewaehlter Reihenfolge und Geschwindigkeit. Die Originaldateien liegen
unveraendert in `SourceAssets/`; die importierten Fassungen stehen in `Content/Characters/Knight/`,
`Content/Characters/Knights/`, `Content/Characters/Wyvern/` und `Content/Props/KiteShield/`.

**Dark Fantasy Knight (Bento Pack) – Aenderungen und Pflichten:** Import mit `Tools/import_dark_knight.py`:
6 Teile (517.488 Dreiecke, 70 Knochen) als ein Skeletal Mesh `SK_Knight`, 3 Materialien mit eigener
Master-Material-Kette (`M_DK_Master` → `MI_DK_Body/_Gauntlet/_Helmet/_Longsword`), Texturen von
4096 auf 2048 Pixel begrenzt (BaseColor sRGB, Normal DirectX, ORM als Masks-Textur), Waffen-Skeletal-Mesh
`SK_Knight_Longsword` auf demselben Skelett (folgt dem Knochen `weapon_r`), 28 der 306 mitgelieferten
Animationsclips importiert (Liste `Tools/analyze_dk_anims.py`-Ergebnis, s. README), alle Clips mit
`RootMotionRootLock = AnimFirstFrame` in-place gestellt, `enable_root_motion = false`. Im Spiel wird
jeder Clip ueber `AnimationSingleNode` mit Startzeit und Abspielrate abgespielt; die Startzeiten sind
aus der gemessenen Waffenknochen-Geschwindigkeit so gewaehlt, dass der schnellste Frame (Treffer) auf
den Trefferzeitpunkt der Faehigkeit faellt. Das Kite-Schild sitzt zusaetzlich am linken Unterarm
(Knochen `hand_l`).

**Wichtig fuer eine Veroeffentlichung (Bento Pack):**
- Die Rohdateien unter `SourceAssets/dark-fantasy-knight/` duerfen laut Lizenz Abschnitt 2 ("Never
  expose raw or editable Asset files ... in open-source source trees") **nicht in ein oeffentliches
  Repository** gelangen: den Ordner vor einem Push aus dem Repo nehmen bzw. ignorieren und nicht mit
  veroeffentlichen. `SourceAssets/` ist derzeit **nicht** in `.gitignore` eingetragen.
- Im fertigen Spiel duerfen die importierten Assets nur in den normalen Build-Archiven stecken
  (nicht als lose, leicht extrahierbare Dateien ausliefern).
- Kein Credit erforderlich ("No credit is required."); die Attributionszeilen unten sind fuer das
  Bento-Pack nicht noetig.
- KI-Offenlegung: Figur und die meisten Animationen wurden mit generativen KI-Werkzeugen erzeugt
  (Konzeptbilder, 3D-Modell mit Tripo, 101 Clips `km_*` mit NVIDIA Kimodo, weitere Clips aus einer
  lizenzierten Motion-Bibliothek); Details in `SourceAssets/dark-fantasy-knight/Character/AI_DISCLOSURE.txt`.
  KI-Material kann in manchen Laendern urheberrechtlich nicht geschuetzt sein (Lizenz Abschnitt 4).

**Attributionszeilen (Copy-and-paste):**

```
"Armoured Knight" by vinish.dev (https://vinish.dev/free-3d-models/), CC BY 4.0 (modified: rescaled and rotated in engine, sword and shield attached) [no longer used]
"Knights" (great-helm, chain-mail, plate-armour, black knight, knight commander, knight errant, lady knight) by vinish.dev (https://vinish.dev/free-3d-models/knights/), CC BY 4.0 (modified: rescaled and rotated in engine, sword and shield attached)
"Wyvern" by vinish.dev (https://vinish.dev/free-3d-models/), CC BY 4.0 (modified: rescaled in engine)
"Kite Shield" by Poly Haven (https://polyhaven.com/a/kite_shield), CC0 1.0
```

**Herkunft der Paket-Downloads:** `SourceAssets/vinish/index.html` und `faceless.html` sind
gespeicherte Seitenkopien der Download-Quelle (Nachweis der Bezugsseite), `knights.zip` ist das
Originalarchiv. Weitere Modelle aus dem Knights-Paket (Squire, Jousting Knight, Man-at-Arms, Bannerman,
Brigandine Knight) und `leather-warrior.glb` liegen nur als ungenutzte Quelldateien in `SourceAssets/`
und sind nicht in `Content/` importiert.

## 3. Referenz-Repositories (nur Recherche, nicht Teil des Spiels)

24 oeffentliche GitHub-Repositories liegen lokal unter `References/` (siehe `Tools/clone_refs.sh`).
Sie wurden nur gelesen; **es wurde kein Code, kein Asset und kein Text daraus in das Spiel uebernommen**.
`References/` ist in `.gitignore` ausgeschlossen und darf nicht mit dem Spiel veroeffentlicht werden.
Die Lizenzangaben stammen aus den LICENSE-/NOTICE-Dateien der jeweiligen Repos (Stand des Klons):

| Repository | Lizenz laut Repo |
| --- | --- |
| tranek/GASDocumentation | MIT |
| tranek/GASShooter | MIT |
| JanSeliv/Bomber | MIT |
| tomlooman/ActionRoguelike | keine LICENSE-Datei (nur lesen) |
| PacktPublishing/Multiplayer-Game-Development-with-Unreal-Engine-5 | MIT |
| munificent/game-programming-patterns | MIT |
| Synock/UE5Inventory | MIT |
| AyaDogGames/GameplayFramework | Apache-2.0 |
| PlayFab/PlayFabMultiplayerUnreal | MIT (Microsoft) |
| mordentral/AdvancedSessionsPlugin | MIT-Textform (ohne SPDX-Kennung) |
| marciocamello/game-animation-sample-toolkit | MIT fuer Code; Assets laut NOTICE von Epic Games |
| realchrisparker/ParagonGAS | keine LICENSE-Datei (nur lesen) |
| seiko-dev/GAS_Combo | MIT |
| nbertoa/ue5-warrior-action-rpg | keine LICENSE-Datei (nur lesen) |
| SAM-tak/GASP-ALS-R | C++-Quellcode MIT; Inhalte unter Epic Content License Agreement |
| KonekoSupremacy/Ue5.4_MultiplayerBattleRoyale | MIT |
| nbertoa/ue5-cpp-multiplayer-shooter | keine LICENSE-Datei (nur lesen) |
| willroberts/ue5-multiplayer-shooter | MIT |
| PoFigGames/OnlineServicesSteam | MIT (plus Unreal-Engine-Hinweis) |
| Roobyx/awesome-game-design | CC BY 4.0 |
| dawdle-deer/awesome-learn-gamedev | CC0 1.0 |
| insthync/awesome-unreal | Unlicense / Public Domain |
| Coop56/awesome-unreal-coop56 | CC0 1.0 |
| GameDev-Toolkit/awesome-GameDev-tool | CC0 1.0 |

Repos ohne Lizenzdatei sind urheberrechtlich geschuetzt; sie wurden weder kopiert noch veraendert noch
weitergegeben. Bei einer spaeteren Veroeffentlichung des Projekts ist `References/` vorher zu entfernen.

## 4. Tools (nur Entwicklung, nicht im Spiel enthalten)

- Git, Git LFS, Python 3.12, Node.js: lokale Entwicklungswerkzeuge.
- `Tools/create_map.py`: eigenes Skript (Epic-Unreal-Python-API), erzeugt die leere Map.
- `Tools/clone_refs.sh`, `Tools/scan_strings.py`: eigene Hilfsskripte.
- Unreal Engine Editor/UnrealBuildTool, MSVC/Windows SDK: Werkzeuge von Epic Games bzw. Microsoft.

## 5. Pflichten fuer eine Veroeffentlichung (Merker)

1. Projektlizenz festlegen und `LICENSE` ergaenzen.
2. `References/` und lokale Logs vor dem Push entfernen (bereits ignoriert).
3. Bei einer Paketierung die Unreal-EULA-Pflichten (Attributionshinweis „Unreal Engine“) erfuellen.
4. Die Attributionszeilen aus Abschnitt 2a sichtbar im Spiel oder in der Spielbeschreibung
   mitfuehren (CC BY 4.0 fuer Knights-Paket und Wyvern; Armoured Knight ist nicht mehr im Einsatz).
5. `SourceAssets/dark-fantasy-knight/` vor einem Push aus dem oeffentlichen Repo nehmen (Bento-Pack-Lizenz
   verbietet Rohdateien in offenen Quellbaeumen) und die KI-Offenlegung des Pakets beachten.
6. Template-Inhalte, die nicht mehr gebraucht werden, vor einem oeffentlichen Release pruefen und ggf.
   entfernen. Vor einer kommerziellen Nutzung sind die Lizenztexte der Referenz-Repos erneut zu pruefen.
