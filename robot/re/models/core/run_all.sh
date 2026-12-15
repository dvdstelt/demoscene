#!/bin/sh
# the event-log runs of notes-core.md section 4 (from robot/re, inside the toolbox): each part from its snapshot
# to about 60 records into the next part (the last one to the exit), hooking only the two parts
cd "$(dirname "$0")/../.."
R=models/core/runs
mkdir -p $R
run() { python3 models/core/run_core.py "$@" --no-frames > $R/$N.log 2>&1; }
N=p0 run --out $R/p0 --frames 280 --events $R/p0.ev --evparts 5b359,6aff0,62fad,5b4bc &
N=p1 run --load snaps/part_5b4bc.snap --out $R/p1 --frames 4230 --events $R/p1.ev --evparts 5b4bc,5e143 &
N=p2 run --load snaps/part_5e143.snap --out $R/p2 --frames 5995 --events $R/p2.ev --evparts 5e143,63069 &
N=p3 run --load snaps/part_63069.snap --out $R/p3 --frames 7655 --events $R/p3.ev --evparts 63069,61640 &
N=p4 run --load snaps/part_61640.snap --out $R/p4 --frames 9520 --events $R/p4.ev --evparts 61640,675a5 &
N=p5 run --load snaps/part_675a5.snap --out $R/p5 --frames 11280 --events $R/p5.ev --evparts 675a5,6a942 &
N=p6 run --load snaps/part_6a942.snap --out $R/p6 --frames 12135 --events $R/p6.ev --evparts 6a942,6b3a4 &
N=p7 run --load snaps/part_6b3a4.snap --out $R/p7 --frames 20000 --events $R/p7.ev --evparts 6b3a4 &
wait
