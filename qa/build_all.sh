#!/bin/bash
cd /home/claude/wt
for spec in ${SPECS}; do
  d=${spec%%:*}; t=${spec##*:}; tag=$(echo $d | tr '/.' '__')
  bd=/home/claude/build/$tag
  echo "=== $d $t $(date +%T)"
  cmake -S $d -B $bd -G Ninja -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_SOURCE_DIR_JUCE=/home/claude/deps/juce -DPRO_PACK_EVALUATION=OFF > $bd.cfg.log 2>&1 || { echo CFGFAIL; tail -5 $bd.cfg.log; continue; }
  ninja -C $bd ${t}_VST3 > $bd.build.log 2>&1 && echo OK || { echo BUILDFAIL; grep -m5 -E 'error' $bd.build.log; }
done
echo ALLDONE
