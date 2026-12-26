#!/usr/bin/env bash
# Clones the study-only reference repositories into References/ (ignored by git).
# Usage: Tools/clone_refs.sh   (from any directory)
set -u
cd "$(dirname "$0")/.."
mkdir -p References
repos=(
  tranek/GASDocumentation
  JanSeliv/Bomber
  tomlooman/ActionRoguelike
  tranek/GASShooter
  PacktPublishing/Multiplayer-Game-Development-with-Unreal-Engine-5
  munificent/game-programming-patterns
  Synock/UE5Inventory
  AyaDogGames/GameplayFramework
  PlayFab/PlayFabMultiplayerUnreal
  mordentral/AdvancedSessionsPlugin
  marciocamello/game-animation-sample-toolkit
  realchrisparker/ParagonGAS
  seiko-dev/GAS_Combo
  nbertoa/ue5-warrior-action-rpg
  SAM-tak/GASP-ALS-R
  KonekoSupremacy/Ue5.4_MultiplayerBattleRoyale
  nbertoa/ue5-cpp-multiplayer-shooter
  willroberts/ue5-multiplayer-shooter
  PoFigGames/OnlineServicesSteam
  Roobyx/awesome-game-design
  dawdle-deer/awesome-learn-gamedev
  insthync/awesome-unreal
  Coop56/awesome-unreal-coop56
  GameDev-Toolkit/awesome-GameDev-tool
)
: > References/_clone_status.log
for repo in "${repos[@]}"; do
  name="${repo##*/}"
  dest="References/$name"
  if [ -d "$dest/.git" ]; then
    echo "SKIP  $repo (exists)" | tee -a References/_clone_status.log
    continue
  fi
  echo "START $repo $(date +%T)" | tee -a References/_clone_status.log
  # core.longpaths avoids "Filename too long" on Windows for deep Unreal project trees.
  if GIT_LFS_SKIP_SMUDGE=1 git -c core.longpaths=true clone --depth 1 --filter=blob:none \
      "https://github.com/$repo.git" "$dest" >> References/_clone_status.log 2>&1; then
    echo "OK    $repo $(date +%T)" | tee -a References/_clone_status.log
  else
    echo "FAIL  $repo" | tee -a References/_clone_status.log
  fi
done
echo "ALL_DONE $(date +%T)" | tee -a References/_clone_status.log
