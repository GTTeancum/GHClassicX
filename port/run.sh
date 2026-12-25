# Build, copy to the Xbox, start, and follow the log for a while.  run.sh [seconds]
cd "$(dirname "$0")/.."
/c/msys64/usr/bin/bash --noprofile --norc port/link.sh > build/port/link.log 2>&1 || { grep -i "error\|fail" build/port/link.log; exit 1; }
rm -f build/port/xbox/port.log
[ build/port/xbox/program.bin -ot build/port/xbox/sent ] || python -B port/xbox.py put build/port/xbox/program.bin program.bin
python -B port/xbox.py put build/port/xbox/default.xbe default.xbe && python -B port/xbox.py settle && python -B port/xbox.py launch default.xbe && cp build/port/xbox/gh2.map build/port/xbox/sent.map && touch build/port/xbox/sent
end=$((SECONDS + ${1:-20}))
while [ $SECONDS -lt $end ]; do
    sleep 1
    timeout 6 python -B port/xbox.py get port.log build/port/xbox/port.log 2>/dev/null
    grep -q STOPPED build/port/xbox/port.log 2>/dev/null && break
done
tail -${LINES_SHOWN:-40} build/port/xbox/port.log
python -B port/xbox.py where | cut -c1-300
