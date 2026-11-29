set -eu
c++ -std=c++23 -g -O1 -fsanitize=address -fno-omit-frame-pointer /out/probe.cpp $(pkg-config --cflags --libs pangoft2) -o /tmp/pango-probe
ldd /tmp/pango-probe > /out/ldd.log
set +e
/tmp/pango-probe > /out/pango-only.log 2>&1
baseline=$?
/tmp/pango-probe --fontconfig-fini > /out/pango-only-fini.log 2>&1
fini=$?
set -e
printf 'Pango-only exit=%s; explicit process Fontconfig shutdown exit=%s\n' "$baseline" "$fini" > /out/summary.log
cat /out/summary.log
