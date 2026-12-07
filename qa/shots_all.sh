#!/bin/bash
B=/home/claude/build
PL="lumen:$B/etbq4f__/Lumen_artefacts/Release/VST3/Lumen.vst3
chroma:$B/etbq4f_compressor/Chroma_artefacts/Release/VST3/Chroma.vst3
prism:$B/etbq4f_eq/Prism_artefacts/Release/VST3/Prism.vst3
gravity:$B/47v9ge_gravity/Gravity_artefacts/Release/VST3/Gravity.vst3
vertex:$B/47v9ge_vertex/Vertex_artefacts/Release/VST3/Vertex.vst3
shear:$B/47v9ge_razor/Razor_artefacts/Release/VST3/Shear.vst3
rack:$B/47v9ge_rack/ProPartnerRack_artefacts/Release/VST3/Pro Partner Rack.vst3
gravity-imm:$B/ce4h8v_gravity/Gravity_artefacts/Release/VST3/Gravity.vst3
rack-imm:$B/ce4h8v_rack/ProPartnerRack_artefacts/Release/VST3/Pro Partner Rack.vst3
velum:$B/lw5zcw_velum/Velum_artefacts/Release/VST3/Velum.vst3
matte:$B/lw5zcw_matte/Matte_artefacts/Release/VST3/Matte.vst3
keel:$B/si4i3l_keel/Keel_artefacts/Release/VST3/Keel.vst3"
for scr in 1366x768:96 1920x1080:96 2560x1440:96 3840x2160:96 3840x2160:144 3840x2160:192 2880x1800:192; do
  res=${scr%%:*}; dpi=${scr##*:}
  while IFS= read -r x; do t=${x%%:*}; p=${x#*:}
    rm -f "/root/Raz Burg AudioCrafts/Window.settings"
    r=$(/home/claude/qa/editor_shot.sh $res $dpi "$p" shots/$t-$res-$dpi.png 2>/dev/null | grep '^{')
    echo "$t $res@$dpi $r"
  done <<< "$PL"
done
