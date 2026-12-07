#!/bin/bash
# usage: editor_shot.sh WxH dpi vst3 out.png
D=:$((RANDOM % 400 + 20))
Xvfb $D -screen 0 ${1}x24 -dpi $2 >/dev/null 2>&1 & XP=$!
sleep 1
echo "Xft.dpi: $2" | DISPLAY=$D xrdb -merge 2>/dev/null
DISPLAY=$D openbox >/dev/null 2>&1 & WP=$!
sleep 1
DISPLAY=$D timeout 60 /home/claude/qa/host/build/RbaQaHost_artefacts/Release/RbaQaHost "$3" editor 0 0 "$4"
kill $WP $XP 2>/dev/null; wait 2>/dev/null
