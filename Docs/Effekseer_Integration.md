# Effekseer in Kronenfall

Effekseer 1.80.8 (EffekseerForUE, offizielles Plugin fuer UE 4.27-5.8) ist als Projekt-Plugin unter
`Plugins/Effekseer/` installiert und in `Kronenfall.uproject` aktiviert (`"Name": "Effekseer"`).
Das Plugin bringt den kompletten Effekseer-Runtime-Quellcode mit (117 .cpp-Dateien in
`Plugins/Effekseer/Source/Effekseer/Private/`) und wird von UBT mitgebaut; es liegen keine
vorgebauten Binaerdateien bei.

Lizenzen: Effekseer und EffekseerForUE stehen unter MIT (Copyright Effekseer Project / Effekseer, Inc.).
Die verwendeten Beispiel-Effekte (offizielles Sample-Paket `Effekseer1.80.8Win`) stehen laut
`Tools/effekseer_src/LICENSE_Samples.txt` unter CC0; eine Nennung von Effekseer und den Autoren ist
erwuenscht, aber nicht Pflicht. Texturen der Effekte sind in `Tools/effekseer_src/<name>/` mitkopiert.

## Gewaehlte Effekte

| Name (Content-Ordner `/Game/Effekseer/<name>/`) | Quelldatei | Ressourcen | Einsatz im Spiel |
| --- | --- | --- | --- |
| `sword_trail` | `Simple_Ribbon_Sword.efkefc` | `Texture/SwordLine01.png` | Schwert-Schnittspur (Ribbon) |
| `hit_sparks` | `Simple_Turbulence_Fireworks.efkefc` | `Texture/Particle01.png`, `Texture/Particle02.png` | Funken bei Treffern |
| `shock_ring` | `Simple_Ring_Shape2.efkefc` | `Texture/Cloud01.png`, `Texture/Flame01.png` | Druckwelle bei schweren Treffern / Parry |
| `ring_plain` | `Simple_Ring_Shape1.efkefc` | keine | einfacher Ring (z. B. Blocken, Sturz) |
| `splash` | `Simple_SpawnMethod1.efkefc` | `Texture/Splash01.png` | Wasserspritzer beim Schwimmen / Laufen |
| `beam` | `Laser01.efkefc` | `Texture/LaserMain01.png`, `Texture/Particle01.png`, `Texture/Particle02.png` | Lichtstrahl (z. B. ueber dem Schwert) |
| `aura` | `Aura01.efkefc` | `Textures/Aura02_T.png`, `Textures/Aura04_T.png`, `Textures/Normal01.png`, `Textures/Particle01.png` | Aura um die Waffe / den Spieler |

Die Sample-Effekte `02_Tktk03/ToonHit`, `Light`, `ToonWater` und `03_Hanmado01/hit_hanmado_0409`
wurden nicht genommen, weil sie eigene `.efkmat`-Materialien und `.efkmodel`-Modelle brauchen; die
hier gewaehlten Effekte kommen mit normalen PNG-Texturen aus und laden zuverlaessig.

## Import

```
UnrealEditor-Cmd.exe <Pfad>/Kronenfall.uproject -run=pythonscript -script=<Pfad>/Tools/import_effekseer.py -unattended -nullrhi -nosplash
```

`Tools/import_effekseer.py` importiert fuer jeden Ordner in `Tools/effekseer_src/` zuerst alle PNGs
als `Texture2D` in den gleichen relativen Unterordner (`/Game/Effekseer/<name>/Texture/...` bzw.
`/Game/Effekseer/<name>/Textures/...`) und danach die `.efkefc` als `UEffekseerEffect` nach
`/Game/Effekseer/<name>/<Dateiname>`. Der Effekt laedt seine Texturen ueber den Pfad
`<Effekte-Ordner>/<relative Textur>.OhneEndung` (StaticLoadObject), deshalb muss der relative Ordner
(`Texture/`, `Textures/`) stimmen. Am Ende jeder Zeile steht `KF_EFK <name> ...`, zum Schluss
`KF_EFK_DONE folders=N`.

## Einbindung in C++

`Source/Kronenfall/Kronenfall.Build.cs`: in `PrivateDependencyModuleNames` (oder
`PublicDependencyModuleNames`) `"Effekseer"` ergaenzen.

Header: `#include "EffekseerSystemComponent.h"`, `#include "EffekseerEffect.h"`,
`#include "EffekseerHandle.h"`.

Ein `UEffekseerSystemComponent` rendert nur, wenn seine 16 Basis-Materialien gesetzt sind
(`OpaqueMaterial`, `TranslucentMaterial`, `AdditiveMaterial`, ... `DistortionAdditive_DD_Material`).
Das mitgelieferte Blueprint `/Effekseer/BluePrints/BP_EffekseerSystem` ist ein Actor mit genau diesem
Component und allen Materialien (`/Effekseer/Materials/M_*_Inst`). Empfohlener Weg:

```cpp
// Einmalig (z. B. im GameMode::BeginPlay): System-Actor in die Welt setzen.
UClass* SysClass = LoadClass<AActor>(nullptr, TEXT("/Effekseer/BluePrints/BP_EffekseerSystem.BP_EffekseerSystem_C"));
AActor* SysActor = GetWorld()->SpawnActor<AActor>(SysClass, FVector::ZeroVector, FRotator::ZeroRotator);
UEffekseerSystemComponent* Efk = nullptr;
if (SysActor)
{
    TArray<UEffekseerSystemComponent*> Comps;
    SysActor->GetComponents(Comps);
    if (Comps.Num() > 0) Efk = Comps[0];
}

// Effekt abspielen (Position ist Weltkoordinate; der System-Actor muss am Ursprung stehen):
UEffekseerEffect* Fx = LoadObject<UEffekseerEffect>(nullptr, TEXT("/Game/Effekseer/hit_sparks/Simple_Turbulence_Fireworks.Simple_Turbulence_Fireworks"));
if (Efk && Fx)
{
    FEffekseerHandle Handle = Efk->Play(Fx, HitLocation);       // FEffekseerHandle UEffekseerSystemComponent::Play(UEffekseerEffect*, FVector)
    Efk->SetEffectScaling(Handle, FVector(1.2f));                // optional
    Efk->SetEffectRotation(Handle, FRotator(0.f, Yaw, 0.f).Quaternion()); // optional
    Efk->SetEffectSpeed(Handle, 1.0f);                            // optional
    Efk->SetEffectAllColor(Handle, FColor::White);                // optional
}
```

Alternativ ohne Blueprint: `NewObject<UEffekseerSystemComponent>(Actor)`, als Root setzen,
`RegisterComponent()` und die 16 Materialien von Hand zuweisen (`LoadObject<UMaterialInstanceConstant>`
auf `/Effekseer/Materials/M_Translucent_Inst` usw.). Der `Play`-Aufruf muss nach `BeginPlay` des
Components erfolgen (SpawnActor im laufenden Spiel erledigt das).

Einzelne Emitter (mit Verfolgen der Position, Looping, `bAutoDestroy`): `UEffekseerEmitterComponent`
(`NewObject`, `Effect` setzen, `RegisterComponent()`, `SetWorldLocation`, `Activate(true)`); der
Component sucht das System automatisch ueber einen `TActorIterator` nach einem Actor mit
`UEffekseerSystemComponent` - der System-Actor muss also vorher in der Welt sein.

Wichtige Signaturen (aus `Plugins/Effekseer/Source/Effekseer/Public/`):

- `FEffekseerHandle UEffekseerSystemComponent::Play(UEffekseerEffect* effect, FVector position)`
- `void SetEffectPosition(FEffekseerHandle handle, FVector position)`
- `void SetEffectRotation(FEffekseerHandle handle, FQuat rotation)`
- `void SetEffectScaling(FEffekseerHandle handle, FVector scaling)`
- `void SetEffectSpeed(FEffekseerHandle handle, float speed)`
- `void SetEffectAllColor(FEffekseerHandle handle, FColor color)`
- `bool Exists(FEffekseerHandle handle) const`
- `void Stop(FEffekseerHandle handle)`
- `FEffekseerHandle` ist eine USTRUCT mit `Effect`, `System`, `ID` (ID == -1 ungueltig).

Hinweise:

- Der `UEffekseerSystemComponent` tickt in `TG_PostUpdateWork`; die Szene wird im eigenen
  Draw-Pass des Plugins gerendert (keine Niagara-/Cascade-Abhaengigkeit).
- Die Texturen werden beim Laden des Effekts ueber `StaticLoadObject` geladen; im Editor-Log steht
  `LogScript: Warning: Failed to load <pfad>`, wenn ein Texturpfad nicht zum Content-Ordner passt.
- `ColorSpace` des Systems steht standardmaessig auf `Gamma`.
