#!/bin/bash

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}

if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR="/$directory/ports/smg"
cd "$GAMEDIR"
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

if [ ! -f gamedata/.prepared ]; then
  export PATCHER_FILE="$GAMEDIR/galaxy-prepare"
  export PATCHER_GAME="Super Mario Galaxy"
  export PATCHER_TIME="5 to 15 minutes"
  $ESUDO chmod +x "$PATCHER_FILE"
  source "$controlfolder/utils/patcher.txt"
  [ -f gamedata/.prepared ] || { pm_message "Game setup did not finish. See smg/setup.log."; sleep 5; pm_finish; exit 1; }
fi

# AmberELEC's GO-Super Gamepad mapping leaves FN unmapped; SDL uses the last mapping given.
if [ "$CFW_NAME" = AmberELEC ] && grep ',GO-Super Gamepad,' <<< "$sdl_controllerconfig" | grep -qv 'rightstick:'; then
  pm_pad=$(grep -m1 ',GO-Super Gamepad,' "$controlfolder/gamecontrollerdb.txt")
  [ -n "$pm_pad" ] && sdl_controllerconfig="$sdl_controllerconfig"$'\n'"$pm_pad"
fi
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
$ESUDO chmod +x "$GAMEDIR/galaxy.${DEVICE_ARCH}"
mkdir -p saves shadercache

$GPTOKEYB "galaxy.${DEVICE_ARCH}" &
pm_platform_helper "$GAMEDIR/galaxy.${DEVICE_ARCH}"
./galaxy.${DEVICE_ARCH} gamedata embedded saves shadercache

pm_finish
