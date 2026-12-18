#!/bin/bash
# Populate emulator with sample meds via AppMessage (does not modify the .pbw or src/).
# usage: populate.sh <platform> <dark 0|1>
P=$1; DARK=$2
E="--emulator $P"
send() { pebble send-app-message $E "$@"; sleep 0.6; }
# settings: repeating alarm, autosnooze on, 15 min, privacy off, dark as given, 1 taker, default buttons
send --int 10000=1 10001=0 10002=1 10003=15 10004=0 10005=6 10019=$DARK 10006=1 10020=0 10021=1 10022=2 --string 10007="Me"
# idx id shape color sched interval name times
send --int 10000=2 10009=0 10010=1 10011=1 10013=0 10014=0 10015=2 10016=0 10018=480 --string 10012="Vitamin D" 10017="480"
send --int 10000=2 10009=1 10010=2 10011=1 10013=0 10014=1 10015=4 10016=0 10018=480 --string 10012="Omega-3" 10017="750"
send --int 10000=2 10009=2 10010=3 10011=1 10013=0 10014=2 10015=6 10016=0 10018=480 --string 10012="Magnesium" 10017="1260"
send --int 10000=2 10009=3 10010=4 10011=1 10013=0 10014=3 10015=5 10016=1 10018=720 --string 10012="Allergy" 10017="480"
send --int 10000=3 10008=4
sleep 1
