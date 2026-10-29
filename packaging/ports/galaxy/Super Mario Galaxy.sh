#!/bin/bash

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
if [ -d /opt/system/Tools/PortMaster ]; then
    controlfolder=/opt/system/Tools/PortMaster
elif [ -d /opt/tools/PortMaster ]; then
    controlfolder=/opt/tools/PortMaster
elif [ -d "$XDG_DATA_HOME/PortMaster" ]; then
    controlfolder="$XDG_DATA_HOME/PortMaster"
else
    controlfolder=/roms/ports/PortMaster
fi

# shellcheck source=/dev/null
source "$controlfolder/control.txt"
# shellcheck source=/dev/null
[ -f "$controlfolder/mod_${CFW_NAME}.txt" ] && source "$controlfolder/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR="/${directory:?}/ports/galaxy"
cd "$GAMEDIR" || exit 1
export SDL_GAMECONTROLLERCONFIG="${sdl_controllerconfig:-}"

# Written by galaxy-setup after every prepared file matched the reference digests.
game_ready() {
    [ "$(cat gamedata/.prepared 2>/dev/null)" = 'RMGE01 revision 0, setup 1' ] &&
        [ -f embedded/StoryProgressTable.bcsv ] && [ -f embedded/GalaxyInfoTable.bcsv ] &&
        [ -f embedded/ErrorMessageArchive.arc ]
}
if ! game_ready; then
    chmod +x ./galaxy-setup ./galaxy-prepare.sh
    export PATCHER_FILE="$GAMEDIR/galaxy-prepare.sh"
    export PATCHER_GAME="Super Mario Galaxy"
    export PATCHER_TIME="10 to 30 minutes"
    # shellcheck source=/dev/null
    source "$controlfolder/utils/patcher.txt"
fi
if ! game_ready; then
    pm_message 'Game setup did not finish. Check galaxy/setup.log.'
    pm_finish
    exit 1
fi

chmod +x ./galaxy
mkdir -p saves
[ -f log.txt ] && mv -f log.txt log.prev.txt
$GPTOKEYB "galaxy" -x &
pm_platform_helper "$GAMEDIR/galaxy"
./galaxy "$GAMEDIR/gamedata" "$GAMEDIR/embedded" "$GAMEDIR/saves" > log.txt 2>&1
pm_finish
