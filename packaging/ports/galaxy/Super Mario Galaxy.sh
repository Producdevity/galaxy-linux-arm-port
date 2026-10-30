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

GAMEDIR="/$directory/ports/galaxy"
cd "$GAMEDIR"
> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

prepared() {
  [ "$(cat gamedata/.prepared 2>/dev/null)" = "RMGE01 revision 0, setup 1" ]
}

# The first launch builds gamedata/ from the disc image in gamefiles/.
if ! prepared; then
  export PATCHER_FILE="$GAMEDIR/galaxy-prepare"
  export PATCHER_GAME="Super Mario Galaxy"
  export PATCHER_TIME="5 to 15 minutes"
  $ESUDO chmod +x "$PATCHER_FILE"
  source "$controlfolder/utils/patcher.txt"
  if ! prepared; then
    pm_message "Game setup did not finish. See galaxy/setup.log."
    sleep 5
    pm_finish
    exit 1
  fi
fi

export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"
$ESUDO chmod +x "$GAMEDIR/galaxy.${DEVICE_ARCH}"
mkdir -p saves shadercache

$GPTOKEYB "galaxy.${DEVICE_ARCH}" &
pm_platform_helper "$GAMEDIR/galaxy.${DEVICE_ARCH}"
./galaxy.${DEVICE_ARCH} gamedata embedded saves shadercache

pm_finish
