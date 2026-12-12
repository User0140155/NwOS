#!/bin/sh
# Build the modular NwDoom demo from .nwh prototypes + .nw implementations.
set -e
cd "$(dirname "$0")"
ROOT="$(cd .. && pwd)"

"$ROOT/compiler/builded/nwc" -h include/level.nwh include/textures.nwh \
    include/player.nwh include/render.nwh include/monsters.nwh \
    include/weapon.nwh include/hud.nwh -o doom.set
"$ROOT/compiler/builded/link" doom.set level.nw textures.nw player.nw \
    render.nw monsters.nw weapon.nw hud.nw main.nw -o NwDoom.nwo

echo "Built: NwDoom/NwDoom.nwo"
