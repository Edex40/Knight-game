# Kronenfall

Mittelalterliches Battle-Royale fuer 100 Spieler (Unreal Engine 5.8, C++, Gameplay Ability System).

Dieser Stand enthaelt zwei spielbare Teile:

- **Arena „Der Hof“** (`/Game/Maps/DerHof`): serverautoritaerer Nahkampf mit Schwert, Schild,
  Block/Parry, Ausweichen, Tritt, Ausdauer und Leben – im Netzwerk mit Dedicated Server, Fenster-Client,
  zwei Trainingspuppen und einem KI-Ritter.
- **Open World „Das Tal der Krone“** (`/Game/Maps/KronenfallTal`, Standard-Map beim Spielstart): etwa
  2 km × 2 km grosses Tal mit unregelmaessigem Gebirgsring und Schneegipfeln, Seen und Fluessen,
  vier Siedlungen, 43 Feldern, sehr dichter Vegetation, Wetter, Klettern und wackelndem Gebuesch.
  Der Spieler ist der „Dark Fantasy Knight“ (Bento Pack) mit Langschwert und Kite-Schild, dazu laufen
  22 Dorfbewohner in sieben verschiedenen Ritter-Modellen umher, und an drei abgelegenen Stellen kreisen
  drei seltene Fluegelgegner (Wyvern), die angreifbar sind.

## Status

| Bereich | Stand |
| --- | --- |
| Editor-Build (`KronenfallEditor Win64 Development`) | erfolgreich |
| Automatischer Kampftest (`-KFCombatTest`) | **64/64 Pruefungen bestanden** |
| Spielerfigur, Waffen, NPCs | im Spiel per Screenshot geprueft: Held mit Langschwert in der rechten Hand und Kite-Schild am linken Arm, Frontaufnahme (`Saved/shot_k5.jpg`) und in der Heldenansicht der neuen Map mitten im Schlag (`Saved/shot_new0.jpg`); Aktionsposen einzeln (`Saved/pose_block.jpg` Schild vor Brust und Kopf, `Saved/pose_sheet.jpg`: schwerer Hieb, Tritt, Ausweichen, Treffer, Kombo-Stufe 2); mit `-KFNPCtTest` stehen alle sieben Ritter-Modelle zugleich in einer Reihe (`Saved/shot_n7.jpg`, Ausschnitt `Saved/shot_n7_row.jpg`): jedes mit Schwert rechts, Schild links (die drei Modelle ohne eingebautes Schild mit Kite-Schild), keine T-Pose |
| Fluegelgegner | per `-KFWyvernTest` geprueft: freier Wyvern nimmt den Spieler wahr und trifft ihn mit 12 Schaden (`bite=OK damage=12 aggro=1`), danach toeten 13 leichte Treffer den festgehaltenen Gegner (150 LP, 12 Schaden pro Treffer); Log `KF_WYVERN_TEST_RESULT PASS swings=13 foeHealth=0 biteDamage=12` (auf der neuen Map erneut bestanden, Aufruf `UnrealEditor-Cmd.exe <Pfad>\Kronenfall.uproject /Game/Maps/KronenfallTal -game -nullrhi -unattended -nosplash -KFStart=0 -KFWyvernTest`; das Spiel beendet sich danach nicht selbst); HUD-Balken „WYVERN [ANGRIFF]“ im Bild (`Saved/shot_y1.jpg`, dort festgehalten) |
| Open World „Das Tal der Krone“ | spielbar; Start im Tal (18 Startpunkte beim Laden ohne Kollisionsfehler), nach dem ISM-Umbau erneut im Screenshot geprueft: Heldensicht zur Burg (`Saved/shot_new0.jpg`), Wald (`Saved/shot_new3.jpg`), Dorfplatz (`Saved/shot_new11.jpg`, mit Dorfbewohner), Seeblick (`Saved/shot_new15.jpg`); vorher zusaetzlich Bruecke (`shot_m7.jpg`), Seeufer (`shot_m8.jpg`) und Seeblick (`shot_m9.jpg`); Klettern an einer 1,8-m-Testwand per Messprobe geprueft (+164 cm, danach `MOVE_Walking`); Busch-Wackeln im Code, nicht im Bild geprueft |
| Performance Open World | `-KFPerf` auf neuer Map: im Mittel **138,4 FPS** statt 85,2 FPS (+62 %), 1-%-Low **115,1 FPS** statt 57,7 FPS (2,0×); Messwerte und Massnahmen im Abschnitt „Performance“ |
| Dedicated Server + Fenster-Client | verbunden ueber `127.0.0.1:7777`; Arena, HUD, Puppen, KI-Ritter, Tod und Respawn im Screenshot geprueft |
| Git / Git LFS | Repository initialisiert, LFS lokal aktiviert, **noch kein Commit** |
| Server-Target (`KronenfallServer`) | Ziel liegt bereit, ist aber mit der installierten Launcher-Engine nicht baubar (siehe unten) |
| Paket-/Shipping-Build | noch nicht erstellt |

Nicht interaktiv geprueft: echte Maus-/Tastatureingaben im Client, ein zweiter menschlicher Client,
ein kompletter Netzwerk-Durchlauf der Open World mit mehreren Spielern. Die Kampflogik selbst ist
ueber den Headless-Test abgedeckt.

## Voraussetzungen

- Windows 10/11 x64
- Unreal Engine **5.8.3** unter `E:\UE_5.8` (Pfad in den Skripten unter `Tools/` anpassbar)
- Visual Studio 2022 Build Tools mit MSVC und Windows SDK (hier: MSVC 14.44, SDK 10.0.19041/10.0.26100)
- Git und Git LFS

## Schnellstart

```bat
Tools\build_editor.bat
```

Konsole 1 (Dedicated Server, Port 7777):

```bat
Tools\run_server.bat
```

Konsole 2 (Client, 1280x720, verbindet zu `127.0.0.1`):

```bat
Tools\run_client.bat
```

Zweiter Spieler auf einem anderen Rechner (Firewall/UDP 7777 auf dem Server erlauben):

```bat
UnrealEditor.exe "<Pfad>\Kronenfall.uproject" <Server-IP> -game -windowed -ResX=1280 -ResY=720
```

Alternativ direkt in einer Konsole:

```bat
E:\UE_5.8\Engine\Build\BatchFiles\Build.bat KronenfallEditor Win64 Development -Project="<Pfad>\Kronenfall.uproject" -WaitMutex -NoHotReload -FromMsBuild

E:\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe "<Pfad>\Kronenfall.uproject" /Game/Maps/DerHof -server -nullrhi -unattended -nosplash -log -port=7777

E:\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe "<Pfad>\Kronenfall.uproject" 127.0.0.1 -game -windowed -ResX=1280 -ResY=720 -nosplash -log
```

Die Map `/Game/Maps/DerHof` ist leer und liegt fertig in `Content/Maps/DerHof.umap`. Die komplette Arena
(Boden, Mauern, Pfeiler, Deckungen, Licht, Himmel, Nebel), Startpunkte, Puppen, Bot und Testlaeufer
spawnt der `AKronenfallGameMode` zur Laufzeit. Nur falls die Map neu erzeugt werden muss:
`Tools\create_map.bat`.

## Steuerung

| Taste | Aktion |
| --- | --- |
| `W A S D` | Bewegen (kamerarelativ) |
| Maus | Umsehen (im Fenster klicken, damit die Maus gefangen wird) |
| Linke Maustaste | Leichter Angriff, 3er-Kombo |
| `Q` | Schwerer Angriff |
| `F` | Tritt (bricht Deckung) |
| Rechte Maustaste (halten) | Blocken, kurzes Parry-Fenster beim Heben |
| Linke Umschalttaste | Ausweichen mit Unverwundbarkeit |
| Leertaste | Springen; vor einer Wand, einem Felsen oder einer Kante (1,05–3,30 m hoch) klettern |

Alle Werte und Regeln stehen in [Docs/Regelwerk.md](Docs/Regelwerk.md).

## Automatischer Kampftest

```bat
Tools\run_combat_test.bat
```

Der Test startet den Server headless mit `-KFCombatTest`, spawnt zwei isolierte Ritter plus eine Puppe
und fuehrt echte GAS-Faehigkeiten aus. Er prueft: leichten Treffer, die vollstaendige 3er-Kombo,
normalen Block, Parry samt Stagger, schweren Treffer, Guard-Break durch Tritt, Ausweichen mit i-frames,
einen Treffer auf die Trainingspuppe, die Blockwirkung statischer Deckung und einen toedlichen
Guard-Break. Am Ende steht im Log:

```
KF_TEST_RESULT PASS  passed=64 failed=0 total=64
```

Log: `Saved\combat_test.log`. Alternativ direkt:

```bat
E:\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe "<Pfad>\Kronenfall.uproject" /Game/Maps/DerHof -server -nullrhi -unattended -nosplash -log -KFCombatTest
```

## Open World: Das Tal der Krone

Start ueber `Tools\run_server.bat` / `Tools\run_client.bat` oder direkt:

```bat
E:\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe "<Pfad>\Kronenfall.uproject" /Game/Maps/KronenfallTal -game -windowed -ResX=1280 -ResY=720 -nosplash
```

- **Gelaende:** Landscape 1009 × 1009 Punkte (2016 m × 2016 m, 2 m Raster), Hoehen −2,0 bis 239,7 m.
  Der Talboden ist nicht flach, sondern rollt mit Wellen, 12 zusaetzlichen Kuppeln und aussermittigen,
  versetzten Huegeln. Der Gebirgsring ist verzerrt und unregelmaessig: breite Massive wechseln sich mit
  Saetteln ab, scharfe Rinnen mit gebogenen Gratlinien sind nur bereichsweise eingeschnitten, 11 Gipfel
  und 10 Vorberge sind verschoben, schief (eine Flanke steil, die andere lang) und haben Nebengipfel und
  zackige Grate. Hoehen ueber etwa 170 m bekommen Schnee, steile Haenge Fels.
- **Klippen und Felsen:** 366 Klippen-Instanzen (Seesteilufer, Burgfels, Berghaenge) sind kleiner und
  in Neigung und Rolle schief gestellt, dazu 7807 Felsen und grosse Bloecke an Haengen, Ufern und auf
  den Vorbergen. Die Klippen nutzen jetzt ihr Stein-Material (vorher fehlte das Usage-Flag
  `InstancedStaticMeshes`, dadurch liefen sie mit dem grauen Gitter-Standardmaterial).
- **Siedlungen:** Hauptdorf, Klosterdorf, Muehle (mit Windmuehlen), Fischerdorf, Seedorf am See,
  Burg auf dem Felsgipfel, Steinbruecke: 34 Gebaeude-Prefabs, 62 Dorf-Props, 93 Trockenmauer-Teile,
  9 Feuerschalen mit Licht und Glut.
- **Felder:** 43 Felder (23 Weizen, 12 Gruenfrucht, 4 gepfluegt, 4 Wiese) mit 12.185 Feldfruechten.
  Weizenboden ist jetzt golden getoent statt grau-sandig.
- **Vegetation (alles in Instanced-Gruppen, `AKronenfallInstanceGroup`):** 45.366 Baeume (Mischwald,
  Fichten, grosse Einzelbaeume und verstreute Feldbaeume), 31.057 Buesche, 104.532 Grasbueschel,
  14.935 Blumen, 10.782 Farne. Buesche wackeln, wenn der Spieler in Bewegung naeher als 175 cm (und
  weniger als 220 cm Hoehenunterschied) vorbeilaeuft. Eine Sichtschneise vom Startpunkt zur Burg haelt
  die Heldenansicht frei. Jede Gruppe ist ein `UInstancedStaticMeshComponent` (kein HISM-Clusterbaum);
  Baeume, Buesche, Felsen, Gras und Feldfruechte sind zusaetzlich in Karten-Zellen geteilt, dazu kommen
  Cull-Distanz und Wind-Abschaltung je Typ (Abschnitt „Performance“).
- **Spielerfigur:** „Dark Fantasy Knight“ v2.0.1 von Bento Pack (eigene Lizenz, kein Credit noetig,
  s. [Docs/Lizenzregister.md](Docs/Lizenzregister.md); 517.488 Dreiecke, 70 Knochen mit Fingern und
  Helfer `weapon_r`, 1,85 m; 4K-Texturen als 2K-Fassungen ueber `M_DK_Master`/`MI_DK_*`, ORM-Textur
  fuer AO/Roughness/Metallic). Langschwert: `SK_Knight_Longsword`, ein eigenes Skeletal Mesh auf
  demselben Skelett, das die Koerperpose kopiert (`SetLeaderPoseComponent`) und ueber den Knochen
  `weapon_r` in jedem Clip in der rechten Hand sitzt. Schild: „Kite Shield“ von Poly Haven (CC0, drei
  Teile, 2K-Texturen), am linken Unterarm ueber die Fingerknochen montiert (`hand_l`, `lowerarm_l`,
  `index_01_l`, `middle_02_l`, `pinky_01_l`); das FBX-Rig hat skalierte Knochen, die Montage rechnet den
  Knochen-Scale heraus. Animation ueber `AnimationSingleNode` (kein Retargeting/AnimBlueprint): 28 Clips
  importiert (`Tools/import_dark_knight.py`), alle Root-Motion-Clips mit `RootMotionRootLock =
  AnimFirstFrame` in-place gestellt. Jede Aktion hat ihren eigenen Clip mit Startzeit und Rate; die
  Startzeit ist so gewaehlt, dass der schnellste Frame des Waffenknochens (Treffer) auf den
  Trefferzeitpunkt der Faehigkeit faellt:

| Aktion | Clip | Startzeit | Rate | sichtbare Dauer |
| --- | --- | --- | --- | --- |
| Leicht 1 (Treffer 0,32 s) | `km_attack_slash` (Schlag aus der Drehung) | 0,35 s | 2,03 | 0,58 s |
| Leicht 2 (Treffer 0,32 s) | `km_attack_thrust` (Ausfallschritt-Stich) | 0,40 s | 2,19 | 0,58 s |
| Leicht 3 (Treffer 0,32 s) | `km_spin_slash` (Drehschlag) | 0,40 s | 2,19 | 0,58 s |
| Schwer (Treffer 0,62 s) | `km_attack_overhead` (Ueberkopfhieb) | 0,30 s | 2,10 | 0,96 s |
| Tritt (Treffer 0,32 s) | `front_kick_02` | 0,05 s | 1,31 | 0,60 s |
| Ausweichen | `km_dodge_back_inplace` | 0,20 s | 2,60 | 0,50 s |
| Blocken (Start) | `km_block` | 0,00 s | 2,00 | 0,55 s |
| Blocken (halten) | `km_guard_high_idle` (Schleife) | – | 1,00 | solange geblockt |
| Parieren | `km_parry_riposte_sword` | 0,45 s | 1,80 | 0,70 s |
| Leichter Treffer | `hit_to_stomach` | 0,00 s | 1,80 | 0,50 s |
| Stagger / Deckung gebrochen | `km_hit_front` | 0,10 s | 1,50 | 0,85 s |
| Leerlauf | `km_idle_combat` (Schleife) | – | 1,00 | – |
| Laufen / Rennen | `walk_inplace` / `run_inplace` | – | Tempo/95 bzw. Tempo/240 | – |

  Nicht verwendete Clips aus dem Import (z. B. `km_attack_slash_sword`, `km_death_forward`,
  `km_warrior_idle_b_sword`) ergaenzen nur das Stand- bzw. Zweihand-Repertoire und liefern fuer Schwert
  plus Schild keine eigene Pose. Der Block beginnt mit `km_block` und haelt danach `km_guard_high_idle`;
  ein Parieren wird nur innerhalb der ersten 0,22 s des Blocks ausgeloest.
- **Dorfbewohner (22):** sieben Modelle aus dem Paket „Knights“ von vinish.dev (CC BY 4.0; great-helm,
  chain-mail, plate-armour, black-knight, knight-commander, knight-errant, lady-knight; 17-Knochen-Rig,
  Clips Idle/Walk/Run). Die Modellwahl ist deterministisch aus Name und Geschlecht. Vier Modelle haben
  ein eingebautes Schild; die drei anderen bekommen das Kite-Schild am linken Unterarm. Alle tragen das
  Schwert in der rechten Hand. Die Montage wird aus der ausgewerteten Idle-Pose berechnet (Handflaeche
  bzw. Unterarm), damit nichts am Ellenbogen oder neben der Hand haengt.
- **Fluegelgegner (3, selten):** „Wyvern“ von vinish.dev (CC BY 4.0, rund 64.000 Dreiecke, Clips
  Idle/Fly/Roar/Attack). Drei feste Stellen abseits der Wege: „WYVERN“ (700, 420), „GRIMSKAR“ (−650, 480),
  „STURMFLUG“ (420, −680) in Metern. Der Gegner kreist in 5,4 m Hoehe ueber seinem Fels, nimmt den
  Spieler ab 36 m wahr, stuerzt sich auf ihn (9 m Reichweite, 2,6 s Abklingzeit, 12 Schaden pro
  Angriff, Sturzflug mit 1,9-facher Fluggeschwindigkeit) und stirbt nach 150 Schaden (13 leichte,
  5 schwere Treffer). Treffer laufen ueber dieselbe Nahkampf-Faehigkeit wie gegen Puppen; ueber ihm
  erscheint ein Namens- und Lebensbalken mit dem Zusatz „[ANGRIFF]“, sobald er verfolgt oder angreift
  (auch nach dem ersten Treffer). Beim Tod faellt er und verschwindet nach 6 s.
- **Klettern (serverautoritaer):** Leertaste vor einer Wand/Felswand/Kante mit 1,05–3,30 m
  Hoehenunterschied. Der Server prueft Wand vor der Brust, Oberkante, festen Boden unter der
  Landeflaeche (duenne Gelaender, Zaeune und Felsspitzen werden abgelehnt), Kopffreiheit und ob die
  Kapsel passt. Der Client schickt nur seine Blickrichtung (`ServerRequestClimb`), `bClimbing` wird
  repliziert. Tod und `ResetForTest` brechen den Klettervorgang ab. Eine eigene Kletteranimation gibt es
  nicht.
- **Wetter und Licht:** Sonne mit weichem Schatten und verstaerktem volumetrischem Streulicht,
  VolumetricClouds, SkyAtmosphere, exponentieller Height Fog mit Volumetric Fog.
- **Rendering:** PBR-Terrain-Material `M_KFTerrain` mit Normal Map, variierender Roughness, AO-Output,
  prozeduralem Noise-Node, zwei gruenen Wiesen-Toenen mit grossflaechigen hellen Flecken, goldenem
  Weizenboden auf Grastextur-Basis und Fels-/Schneeschichtung nach Neigung und Hoehe. Post Process mit
  Ambient Occlusion, Filmic/ACES-Tone-Mapping, Bloom, Vignette.
- **Map neu bauen** (dauert etwa eine halbe bis zwei Minuten):
  `python Tools/build_world_data.py` → `python Tools/place_village.py` →
  `UnrealEditor-Cmd.exe <Pfad>/Kronenfall.uproject -run=pythonscript -script=<Pfad>/Tools/build_world.py -unattended -nullrhi -nosplash`.
  Bericht: `Saved/build_world_report.txt`, Vorschau: `Saved/world_preview.png`.

### Debug-Schalter fuer die Open World

| Schalter | Wirkung |
| --- | --- |
| `-KFStart=N` | waehlt einen Startpunkt. N ist der Index in der nach Aktorname sortierten Liste: 0 = `PlayerStart_0` (Heldensicht), 1 = `PlayerStart_1`, 2 = `PlayerStart_10`, 3 = `PlayerStart_11`, 4 = `PlayerStart_12`, 5–9 = `PlayerStart_13`–`17`, 10 = `PlayerStart_2`, 11 = `PlayerStart_3` (Dorf), 12 = `_4`, 13 = `_5`, 14 = `_6`, 15 = `_7` (Seeblick), 16 = `_8`, 17 = `_9` |
| `-KFStill` | friert Eingaben und Bewegung ein (fuer Screenshots) |
| `-KFCloseup` | dreht die Kamera vor den Spieler (Waffen- und Posenkontrolle); der Spieler dreht sich dabei nicht mehr mit der Kamera |
| `-KFStill -KFPose=<name> [-KFHold=<s>]` | spielt 3 s nach Spielstart eine Aktion und friert den Clip `-KFHold` Sekunden spaeter ein (Standard 0,30 s), dann schreibt das Spiel ein Bild nach `Saved/Shots/pose_<name>.png`. `name`: `light0`/`light1`/`light2` (leichte Kombo), `heavy`, `kick`, `dodge`, `parry`, `hit`, `stagger`, `block` (z. B. `-KFPose=light1 -KFHold=0.34`) |
| `-KFPerf [-KFPerfSettle=8] [-KFPerfTime=10]` | misst im Open-World-Spiel die Bildzeiten (nach `Settle` Sekunden fuer `Time` Sekunden), schreibt `KF_PERF_RESULT start=.. avgFps=.. low1Fps=.. avgMs=.. low1Ms=.. medMs=.. maxMs=.. frames=.. cvars=[..]` ins Log und beendet sich |
| `-KFCvar="name=wert;name2=wert"` | setzt Konsolen-Variablen vor der `-KFPerf`-Messung (A/B-Tests, z. B. `-KFCvar="r.Shadow.Virtual.Enable=0"`) |
| `-KFNPCtTest` | stellt sieben Dorfbewohner (vier Maenner, drei Frauen) in einer Reihe vor Startpunkt 0, je eines der sieben Modelle, und dreht die Standkamera auf die Reihe |
| `-KFWyvernTest` | stellt einen Wyvern 15 m vor Startpunkt 0. Erste Phase: er fliegt frei, muss den Spieler angreifen und 12 Schaden machen (`bite=OK`). Zweite Phase: er wird festgehalten und mit 13 leichten Treffern getoetet. Logzeilen `KF_WYVERN_TEST ...`, am Ende `KF_WYVERN_TEST_RESULT PASS swings=13 foeHealth=0 biteDamage=12` (bei Fehlschlag `FAIL noBite` oder `FAIL knightMissingOrDead`) |

## Performance

Messung: Windows 11, Intel Core i5-14600KF, GeForce RTX 4070 SUPER, 1280×720 im Fenster, `-game`, Vsnyc
aus, je Startpunkt 8 s einschwingen und 10 s messen (`-KFPerf`); Avg = mittlere Bilder pro Sekunde,
1-%-Low = Durchschnitt der langsamsten 1 % der Bilder. Gleicher Rechner, gleiche Einstellungen; geaendert
wurde nur die Map (alte Fassung: HISM-Gruppen, Gebaeudeteile/Props/Wasser/Feuerschalen als einzelne
Static-Mesh-Actoren, Standard-Schattenaufloesung) und die Engine-Konfiguration.

| Startpunkt | vorher Avg / 1-%-Low | nachher Avg / 1-%-Low |
| --- | --- | --- |
| 0 Heldensicht | 91,9 / 66,2 | **140,6 / 115,8** |
| 3 Wald | 85,7 / 56,1 | **113,4 / 96,6** |
| 11 Dorf | 81,9 / 55,1 | **145,9 / 118,6** |
| 15 Seeblick | 88,6 / 57,6 | **138,3 / 116,2** |
| 12 | 77,7 / 53,4 | **153,6 / 128,3** |
| Mittel | 85,2 / 57,7 | **138,4 / 115,1** (+62 % Avg, 2,0× 1-%-Low) |

Nachmessen mit `bash Tools/_perf.sh <tag> <start> [-KFCvar="name=wert;..."]` (ein Spielstart, Zeile
`PERF <tag> start=.. avgFps=.. low1Fps=..`, Log `Saved/perf_<tag>.log`); die Messung ist in den
Debug-Schaltern (`-KFPerf`, `-KFCvar`) beschrieben.

Was gebaut wurde (`Tools/build_world.py`, `AKronenfallInstanceGroup`):

- **Einzel-Aktoren als Instanced-Gruppen:** 2605 Gebaeudeteile → 1034 ISM-Gruppen (je Gebaeude und
  Mesh), 62 Props → 13, 121 Wasserflaechen (See und Flussstuecke) → 1, 27 Feuerschalen-Teile → 2 (dazu die
  9 Lichter). Fuer alle betroffenen Basis-Materialien setzt der Map-Build das Usage-Flag
  `InstancedStaticMeshes` (`ensure_material_usage`); ohne das rendern Instanzen mit dem grauen
  Gitter-Standardmaterial.
- **ISM statt HISM** fuer die 227.030 Vegetations-Instanzen: kein Cluster-Baum mehr, Nanite erledigt das
  GPU-Culling.
- **Karten-Zellen, Cull-Distanz und Wind-Abschaltung je Typ** (`UInstancedStaticMeshComponent`:
  `SetCullDistances` und `SetWorldPositionOffsetDisableDistance`). Jede Zelle ist eine eigene Komponente
  mit engem Bounds (die Engine kann ferne Zellen darueber verwerfen); zusaetzlich blendet
  `SetCullDistances` jede Instanz ab ihrer Entfernung aus. Wind aus heisst: oberhalb dieser Entfernung verschiebt das Material keine Scheitelpunkte mehr, ferne
  Schatten- und Beleuchtungs-Caches bleiben gueltig.

| Typ | Instanzen | ISM-Gruppen | Zelle | Cull-Ende | Wind aus ab |
| --- | --- | --- | --- | --- | --- |
| Baeume | 45.366 | 1434 | 160 m | 560 m | 180 m |
| Buesche | 31.057 | 461 | 96 m | 150 m | 60 m |
| Felsen | 7807 | 692 | 250 m | 320 m | – |
| Klippen | 366 | 6 | eine Gruppe je Mesh | – | – |
| Gras | 104.532 | 3409 | 100 m | 90 m | 40 m |
| Feldfruechte | 12.185 | 134 | 100 m | 100 m | 45 m |
| Blumen | 14.935 | 15 | eine Gruppe je Mesh | – | 45 m |
| Farne | 10.782 | 5 | eine Gruppe je Mesh | – | 50 m |
| Mauern | 93 | 4 | eine Gruppe je Mesh | – | – |

  Cull-Ende ist die Entfernung, ab der eine Zelle ganz ausgeblendet wird; Gras, Blumen, Feldfruechte
  und Farne werfen keine Schatten, Buesche seit dem Umbau auch nicht mehr, Baeume, Felsen, Klippen und
  Gebaeude schon.
- **Schattenaufloesung:** `r.Shadow.Virtual.ResolutionLodBiasDirectional=0.5` in
  `Config/DefaultEngine.ini` (`[SystemSettings]`): die Seiten der virtuellen Schattenkarte der Sonne
  werden mit halber Aufloesung gerendert. Bei Startpunkt 3 (Wald, dichter Baumbestand) gemessen:
  81,1 → 116,5 FPS mit Bias 0,5, 116,0 FPS mit Bias 1,0; Startpunkt 11 (Dorf): 137,0 → 147,0 FPS. Die
  Schatten bleiben scharf, nur die Kanten werden etwas weicher.
- **Gemessen und verworfen** (alle bei Startpunkt 3, jeweils mit `-KFCvar`):
  `r.Shadow.Virtual.Enable=0` (Cascade-Shadows statt Virtual Shadow Maps) → 59,2 FPS statt 81,1, also
  deutlich langsamer; Lumen aus (`r.DynamicGlobalIlluminationMethod=0;r.ReflectionMethod=0`) → 100,5 FPS,
  aber indirektes Licht und Reflexionen gehen verloren; `r.Shadow.Virtual.SMRT.RayCountDirectional=4`
  zusaetzlich zu Bias 1 → 115,4 FPS, kein Gewinn; `r.VolumetricFog.GridPixelSize=16` und
  `r.VolumetricCloud.ViewRaySampleMaxCount=32` → allein 85,4 FPS, zusammen mit dem Schatten-Bias 117,0
  FPS (kein Zusatzgewinn), daher nicht gesetzt; `r.ScreenPercentage=50` → 125,8 FPS, das ist reine
  Aufloesungsskalierung und bleibt dem Spieler ueberlassen.
- **Material-Usage-Flags:** `M_KFSpire` (Schieferdach der Burgtuerme, Material-Override der
  Kegel-Instanzen) und `M_DK_Master`/`MI_DK_*` (Ritter, Flag `SkeletalMesh`) tragen ihr Usage-Flag jetzt.
  Vorher liefen die Turmdaecher mit dem grauen Standardmaterial und im Log standen fuer beide
  `missing usage flag ... Default Material will be used`-Warnungen; im aktuellen Spiel-Log kommt keine
  mehr vor.

## Was enthalten ist

- **GAS serverautoritaer:** fuenf Faehigkeiten (`LightAttack`, `HeavyAttack`, `Kick`, `Block`, `Dodge`),
  Attribute `Health`/`MaxHealth`/`Stamina`/`MaxStamina`, Schaden als transienter Instant-GameplayEffect,
  Zustaende als Loose GameplayTags mit replizierten Snapshots/Flags. Schaden: leicht 12, schwer 30,
  Tritt 8.
- **Charakter:** Third-Person-Kamera, Enhanced Input zur Laufzeit (keine Input-Assets noetig),
  Dark-Fantasy-Knight-Mesh mit Einzelclip-Animation (Clip-Tabelle mit Startzeit/Rate), Langschwert als
  pose-kopiertes Skeletal Mesh, Kite-Schild am linken Unterarm, Ragdoll beim Tod, Respawn ueber den
  Server. Derselbe Held wird als KI-Ritter in der Arena genutzt.
- **KI:** ein einfacher Ritter (`AKronenfallBotCharacter` + `AKronenfallBotController`) mit Annaeherung,
  Angriffen, Kick gegen Blockende und reaktivem Blocken. In der Open World: 22 Dorfbewohner
  (`AKronenfallVillager`) und drei Fluegelgegner (`AKronenfallWingedFoe`).
- **Welt:** 40 x 40 m Arena „Der Hof“ mit Deckungen, Eckpfeilern, zwei Pylonen, Sonne, SkyAtmosphere,
  SkyLight und HeightFog; zwei Trainingspuppen mit eigenem GAS-ASC und Lebensanzeige. Deckungen,
  Pfeiler und Mauern blockieren Angriffe (Sichtlinie auf Brusthoehe); Deckungen sind ueberspringbar
  (Sprung-Scheitelhoehe ca. 184 cm).
- **HUD:** Canvas-HUD mit Titel, Lebens-/Ausdauerbalken, Status, Steuerungshilfe, Kampfmeldungen,
  Namens-/Lebensbalken ueber Rittern, Puppen und Fluegelgegner sowie „BESIEGT“-Overlay.
- **Test:** `AKronenfallCombatTestRunner` fuer den Headless-Smoketest.

## Projektstruktur

```
Kronenfall.uproject
Config/                     DefaultEngine/Game/Input/Editor
Content/                    Assets (Characters/DarkKnight, Characters/Knights, Characters/Wyvern, Characters/Knight
                            [Altbestand], Props/KiteShield, LevelPrototyping, Anims, Megascans, ThirdParty/Spruce,
                            Nanite_Env_Bundle_1, Abandoned_Cathedral, Kronenfall) + Maps/DerHof.umap, Maps/KronenfallTal.umap
SourceAssets/               heruntergeladene Original-Modelle (GLB/FBX, Lizenzen; Dark-Fantasy-Knight-Pack unter
                            SourceAssets/dark-fantasy-knight/ - darf laut Lizenz nicht in ein oeffentliches Repo)
Source/Kronenfall/
  AbilitySystem/            AttributeSet, GameplayEffects, Faehigkeiten (Nahkampf, Block, Dodge)
  AI/                       KronenfallBotController
  Characters/               KronenfallCharacter, KronenfallBotCharacter, KronenfallVillager, KronenfallWingedFoe
  Combat/                   Typen, KronenfallCombatTestRunner
  UI/                       KronenfallHUD
  World/                    KronenfallArena, KronenfallTrainingDummy, KronenfallInstanceGroup (ISM-Gruppen fuer
                            Vegetation, Gebaeudeteile, Props, Wasser, Feuerschalen), KronenfallLandscapeBuilder
  KronenfallGameMode.*      baut die Welt, Startpunkte, Bot-Respawning, Debug-Schalter
  KronenfallPlayerController.*  Kamera-/Eingabesteuerung, Nachrichten, Respawn
Docs/                       Regelwerk.md, Lizenzregister.md
Tools/                      Build-/Start-Skripte, create_map.py, build_world_data.py, place_village.py, build_world.py,
                            import_models.py (Dorfbewohner/Wyvern/Schild), import_dark_knight.py (Held + Langschwert +
                            Clips), analyze_dk_anims.py (Treffer-Frames der Clips), _perf.sh (FPS-Messlauf),
                            world_data/ (heightmap.r16,
                            ground_mask.png, world.json, placements.json, prefabs.json)
References/                 Nur-Lese-Recherche-Repos (per .gitignore ausgeschlossen)
```

## Bekannte Grenzen und Abweichungen vom urspruenglichen Plan

- **Open World:** Klettern nutzt die vorhandene Bewegung statt einer eigenen Kletteranimation;
  Subsurface Scattering ist nicht umgesetzt; Gras, Blumen und Weizen werfen keine Schatten. Nur Felsen,
  Klippen und Mauern haben Kollision (darauf kann man klettern); Baeume, Buesche und Farne sind ohne
  Kollision und rein dekorativ. Klettern auf echten Kartenobjekten (Fels, Brueckengelaender, Hauswand)
  und das Busch-Wackeln im Bild wurden nicht einzeln geprueft. Ein Client-Server-Lauf mit Klettern wurde
  nicht gemessen.
- **Animation der neuen Modelle:** kein Retargeting und kein AnimBlueprint; alle neuen Meshes
  (Held, Bot, Dorfbewohner, Wyvern) laufen im `AnimationSingleNode`-Modus mit den mitgelieferten Clips.
  Der Held und der KI-Ritter teilen sich dieselben Clips. Clips werden hart umgeschaltet (kein
  Cross-Fade, keine Blend-Baeume); Lauf- und Rennclip werden nur ueber die Abspielrate an das Tempo
  angepasst, bei Richtungswechseln und an Kanten kann es deshalb etwas Fussrutschen geben. Der linke Arm
  wird nicht per IK an den Schild festgenagelt: der Schild haengt an den Knochen der linken Hand und
  folgt der Clip-Pose (darum bewegt sich beim Blocken der ganze Koerper mit). Der Koerper dreht sich
  weiterhin zur Kamera, ein Lock-on oder eine Drehung des Koerpers in Angriffsrichtung gibt es nicht.
  Beim Dorfbewohner gibt es keinen Angriffsclip; sie sind friedliche Dorfleute. Schild und Schwert des
  Ritters werden beim Erzeugen einmal an den Handknochen ausgerichtet (`AttachKnightEquipment` in
  `BeginPlay`); die Dorfbewohner werden im ersten Tick nach dem Modellwechsel montiert.
- **Fluegelgegner:** kein GAS, keine Fernattacke, keine Sprung-/Kletterinteraktion; er bleibt ueber
  seinem Felsrevier (Flugradius 13 m, Hoehe 5,4 m), verfolgt den Spieler nur im Umkreis von 36 m und
  fliegt in der Arena „Der Hof“ nicht vor. Er ist der einzige Gegnertyp der Open World.
- **Engine 5.8.3 statt 5.8.4:** Auf dem Rechner ist `E:\UE_5.8` mit 5.8.3 installiert. Ein Update ueber
  den Epic Launcher war ohne Epic-Login nicht moeglich. Build und Tests laufen auf 5.8.3.
- **Kein Fab-/Marketplace-Download:** Ohne Epic-Login wurden keine Marketplace-Pakete geladen. Die
  neuen Figuren stammen von vinish.dev (CC BY 4.0) und Poly Haven (CC0); Details und
  Attributionszeilen stehen in [Docs/Lizenzregister.md](Docs/Lizenzregister.md).
- **Keine Client-Prediction/Lag-Kompensation:** Der Client sendet nur Server-RPCs; Treffer, Schaden und
  Zustaende entscheidet der Server. Standard-CharacterMovement laeuft unveraendert.
- **Animations-Notify-Warnung:** `AM_ComboAttack` und `AM_ChargedAttack` stammen aus dem Template und
  verweisen in Anim-Notifies auf das Template-Modul `/Script/TP_ThirdPerson`. Das Modul gibt es hier
  nicht; beim Laden erscheint eine Linker-Warnung. Die alten Montagen werden von den neuen Modellen
  nicht mehr benutzt.
- **Dedicated-Server-Target:** `Build.bat KronenfallServer ...` bricht mit „Server targets are not
  currently supported from this engine distribution.“ ab (installierte Launcher-Engine). Der Server
  laeuft deshalb ueber `UnrealEditor-Cmd.exe ... -server`.
- **Greybox-Umfang:** keine Runde, kein Kreis, kein Loot, kein Matchmaking, keine 100 Spieler, kein
  Paket-Build. Der KI-Ritter ist ein Uebungsgegner, kein vollwertiger Kampf-Bot.
- **Git:** Kein Commit und kein Push angelegt; `References/` ist lokal und nicht fuer eine
  Veroeffentlichung gedacht.
