#!/bin/bash
# usage: pluginval_all.sh tag:vst3 ...
mkdir -p /home/claude/qa/pluginval
for x in "$@"; do t=${x%%:*}; p=${x#*:}
  echo "=== $t $(date +%T)"
  timeout 2400 xvfb-run -a /home/claude/deps/pluginval --strictness-level 10 --validate-in-process \
    --sample-rates 44100,48000,96000,192000 --block-sizes 1,7,64,512,4096 \
    --timeout-ms 900000 --validate "$p" > /home/claude/qa/pluginval/$t.log 2>&1
  echo "exit $?"; grep -E "FAILED|!!!|\*\*\* FAILED|ALL TESTS PASSED|SUCCESS" /home/claude/qa/pluginval/$t.log | head -5
done
