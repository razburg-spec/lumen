#!/bin/bash
for spec in etbq4f/.:Lumen:LUMEN etbq4f/compressor:Chroma:CHROMA etbq4f/eq:Prism:PRISM 47v9ge/gravity:Gravity:GRAVITY 47v9ge/vertex:Vertex:VERTEX 47v9ge/razor:Razor:RAZOR ce4h8v/gravity:Gravity:GRAVITY ce4h8v/vertex:Vertex:VERTEX ce4h8v/razor:Razor:RAZOR lw5zcw/velum:Velum:VELUM lw5zcw/matte:Matte:MATTE si4i3l/keel:Keel:KEEL; do
  IFS=: read d t o <<< "$spec"; tag=$(echo $d | tr '/.' '__'); bd=/home/claude/build/$tag
  echo "=== $d $(date +%T)"
  cmake -S /home/claude/wt/$d -B $bd -D${o}_STATE_TEST=ON > /dev/null 2>&1 || { echo CFGFAIL; continue; }
  ninja -C $bd ${t}StateTest > $bd.state.log 2>&1 || { echo BUILDFAIL; grep -m3 error $bd.state.log; continue; }
  exe=$(find $bd -type f -name "${t}StateTest" -perm -u+x | head -1)
  "$exe" 2>&1 | tail -6; echo "exit ${PIPESTATUS[0]}"
done
echo ALLDONE
