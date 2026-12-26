# Kronenfall – Regelwerk (Phase 1: Kampf-Greybox „Der Hof“)

Fernziel ist ein mittelalterliches Battle-Royale mit 100 Rittern. Dieser Stand regelt allein das Duell
im Hof: zwei bis beliebig viele Ritter (praktisch getestet mit einem Server und einem Client),
Trainingspuppen und ein KI-Ritter. Es gibt noch keine Runde, keinen Kreis und keinen Sieger-Bildschirm.
Ein besiegter Ritter erwacht nach kurzer Zeit am naechsten Startpunkt wieder.

## 1. Steuerung

| Eingabe | Aktion |
| --- | --- |
| `W A S D` | Bewegen, kamerarelativ |
| Maus | Umsehen (Yaw/Pitch) |
| Linke Maustaste | Leichter Angriff (3er-Kombo) |
| `Q` | Schwerer Angriff |
| `F` | Tritt |
| Rechte Maustaste halten | Blocken; beim Heben entsteht ein Parry-Fenster |
| Linke Umschalttaste | Ausweichen |
| Leertaste | Springen |

## 2. Ritter, Leben und Ausdauer

- Jeder Ritter startet mit **100 Leben** und **100 Ausdauer** (Maximum jeweils 100).
- Ausdauer regeneriert mit **16 pro Sekunde**, aber erst **0,85 s** nach der letzten Ausgabe. Waehrend
  Blocken, Ausweichen und Angriff ruht die Regeneration.
- Jede Aktion kostet Ausdauer im Voraus. Reicht die Ausdauer nicht, wird die Aktion nicht ausgefuehrt.
- Faellt Leben auf 0 oder darunter, ist der Ritter **besiegt**: Bewegung und Faehigkeiten sind aus, der
  Koerper wird zur Ragdoll. Der Server entfernt den Ritter nach 2,0 s; der Spieler wird 1,6 s spaeter
  am naechsten von acht Startpunkten neu geboren (insgesamt etwa 3,6 s nach dem Tod).
- Der KI-Ritter erscheint nach seinem Tod nach etwa 4,5 s erneut.

## 3. Angriffe

Alle Angriffe sind serverautoritaer. Der Treffer wird als Kugel-Sweep entlang der Blickrichtung
ausgewertet (Start 30 cm vor dem Ritter, Reichweite und Radius laut Tabelle). Jeder Angriff trifft jeden
gueltigen Gegner hoechstens einmal. Statische Geometrie schuetzt: Liegt zwischen Angreifer und Ziel
auf Brusthoehe eine Deckung, ein Pfeiler oder eine Mauer, wird der Treffer verworfen.

| Angriff | Schaden | Ausdauer | Treffer nach | Dauer | Reichweite / Radius | Block-Ausdauerkosten | Wirkung |
| --- | ---: | ---: | ---: | ---: | --- | ---: | --- |
| Leicht | 12 | 12 | 0,32 s | 0,58 s | 165 cm / 72 cm | 12 | kein Stagger; 3er-Kombo moeglich |
| Schwer | 30 | 28 | 0,62 s | 0,96 s | 185 cm / 85 cm | 32 | Ziel wird 0,35 s benommen (nur bei ungeblocktem Treffer) |
| Tritt | 8 | 22 | 0,32 s | 0,60 s | 150 cm / 62 cm | 35 | hoher Block-Ausdauerverbrauch, bricht Deckungen leicht |

**Leichter Angriff und Kombo:** Drei leichte Angriffe hintereinander bilden eine Kombo (Schritt 1, 2, 3
mit wechselnder Animation). Ab 0,36 s nach dem Start oeffnet sich das **Kombo-Fenster**; ein weiterer
leichter Angriff bricht den laufenden Angriff ab und startet den naechsten Schritt. Ohne Anschluss
endet der Angriff nach 0,58 s. Liegt der naechste leichte Angriff mehr als 1,2 s nach dem letzten,
beginnt die Kombo wieder bei Schritt 1 (ebenso nach Schritt 3).

**Waehrend eines Angriffs** (vor dem Kombo-Fenster) sind alle weiteren Angriffe, Blocken und Ausweichen
gesperrt. **Im Kombo-Fenster** (0,36 s bis 0,58 s) ist nur der naechste leichte Angriff erlaubt; Tritt,
schwerer Angriff, Blocken und Ausweichen sind gesperrt. Ein Treffer auf einen Benommenen ist moeglich;
Benommenheit verhindert eigene Aktionen.

## 4. Blocken und Parieren

- Blocken wird mit gehaltener rechter Maustaste ausgefuehrt und bleibt aktiv, bis die Taste losgelassen,
  die Deckung gebrochen oder der Ritter benommen oder besiegt wird. Waehrend des Blockens bewegt sich
  der Ritter nur mit 185 cm/s.
- **Parry-Fenster:** In den ersten **0,22 s** nach dem Heben der Deckung pariert ein frontaler Treffer.
- **Nur fronale Treffer** zaehlen: Der Angreifer muss innerhalb eines Kegels von etwa ±81° vor dem
  Blockenden stehen (Skalarprodukt Blickrichtung zu Angreifer >= 0,15). Treffer von hinten oder von
  der Seite sind ungeblockte Treffer.

**Parry (Treffer im Parry-Fenster):**

- Der Verteidiger nimmt keinen Schaden, verliert keine Ausdauer und erhaelt **+15 Ausdauer** (bis
  maximal 100).
- Der Angreifer wird **1,2 s benommen**; sein Angriff wird sofort abgebrochen. Bereits bezahlte
  Ausdauer ist verloren.

**Normaler Block (Treffer nach dem Parry-Fenster):**

- Der Schaden sinkt auf **15 %** des Rohschadens (Leicht 1,8; Schwer 4,5; Tritt 1,2).
- Der Verteidiger zahlt die Block-Ausdauerkosten des Angriffs (Leicht 12, Schwer 32, Tritt 35).
- Die Deckung bleibt bestehen, solange die Ausdauer reicht.

**Guard-Break (Deckung bricht):**

- Reicht die Ausdauer nicht fuer die Block-Kosten, bricht die Deckung sofort: Die Restausdauer faellt
  auf 0, der Schaden betraegt **60 %** des Rohschadens (Leicht 7,2; Schwer 18; Tritt 4,8), der Ritter
  wird **1,4 s benommen** und die Deckung endet.
- Faellt die Ausdauer waehrend des Blockens auf 0 (oder darunter), bricht die Deckung ebenfalls: Der
  Angriff wird abgebrochen, der Ritter wird **1,1 s benommen**.
- Ein Guard-Break durch Schaden kann den Ritter besiegen, wenn das Leben auf 0 faellt.

## 5. Ausweichen

- Ausweichen kostet **20 Ausdauer**, dauert **0,32 s** und bewegt den Ritter mit **880 cm/s** in
  Richtung der aktuellen Bewegungsabsicht (ohne Richtungseingabe nach hinten).
- Waehrend der gesamten 0,32 s ist der Ritter **unverwundbar (i-frames)**: Angriffe, die in dieser Zeit
  eintreffen, werden als „ausgewichen“ gewertet – kein Schaden, keine Ausdauerkosten, kein Parry.
- Ausweichen ist gesperrt, waehrend der Ritter angreift, blockt, benommen, besiegt oder in einem
  Kombo-Fenster ist.

## 6. Bewegungsgeschwindigkeiten

| Zustand | Tempo |
| --- | ---: |
| Normal | 520 cm/s |
| Angriff laufend | 320 cm/s |
| Kombo-Fenster | 430 cm/s |
| Blockend | 185 cm/s |
| Benommen | 115 cm/s |
| Ausweichen | 880 cm/s (0,32 s) |

Springen: Absprunggeschwindigkeit 600 cm/s (Scheitelhoehe ca. 184 cm), Luftkontrolle 30 %.
Deckungen (140 cm hoch) sind ueberspringbar.

## 7. Zustaende und Vorrang

- Zustaende sind `Dead`, `Staggered`, `Blocking`, `ParryWindow`, `Dodging`, `Invulnerable`, `Attacking`
  und `ComboWindow`.
- Vorrang bei eintreffenden Treffern: **Ausweichen (i-frames) vor Block/Parry vor Schaden**.
- Benommenheit (`Staggered`) bricht laufende Faehigkeiten ab und sperrt alle Aktionen fuer die Dauer.
- Der Tod bricht ebenfalls alle Faehigkeiten ab und beendet Deckung, Parry-Fenster und Ausweichen.

## 8. Trainingspuppen und KI-Ritter

- Zwei Trainingspuppen stehen bei (-450, ±350). Sie haben 100 Leben, nehmen Schaden durch dieselben
  Angriffe, wanken sichtbar, zeigen ihre Lebensanzeige ueber sich und werden nach einem Besiegen
  (Leben 0) 1,6 s nach dem letzten Treffer vollstaendig zurueckgesetzt. Sie greifen nicht an.
- Der KI-Ritter startet bei (750, 0), sucht sich den naechsten lebenden Spieler, schliesst auf
  105–165 cm Abstand auf und greift nach einer kurzen Schonfrist von 3 s an. Er nutzt ueberwiegend
  leichte Angriffe, gelegentlich schwer (22 %), tritt bevorzugt gegen blockende Spieler (65 %) und
  hebt reaktiv die Deckung, wenn ein Spieler in seiner Naehe ausholt. Zwischen Angriffen liegen
  etwa 1,5–2,1 s.

## 9. Arena „Der Hof“

40 x 40 m grosse Flaeche (Oberflaeche auf Z = 0), umschlossen von 3,2 m hohen Mauern bei ±2050 cm.
Vier Eckpfeiler bei (±1650, ±1650), vier niedrige Deckungen bei (±800, ±1000), zwei Pylonen bei
(0, ±1400). Acht Startpunkte liegen auf den Achsen (1550 cm) und Diagonalen (1100 cm) und blicken zur
Mitte. Sonne, Himmel, Echtzeit-Skylight und leichter Nebel werden mit der Arena erzeugt.
