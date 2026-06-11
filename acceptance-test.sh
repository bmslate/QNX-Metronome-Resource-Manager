#!/bin/sh

sleep 5
echo "a) No arguments - expect usage message"
./metronome
sleep 5

echo ""
echo "b) Start metronome 120 bpm 2/4"
./metronome 120 2 4 &
PID=$!
sleep 5

echo ""
echo "c) Status check"
cat /dev/local/metronome
sleep 5

echo ""
echo "d) Help info"
cat /dev/local/metronome-help
sleep 5

echo ""
echo "e) Set to 100 bpm 2/4"
echo set 100 2 4 > /dev/local/metronome
sleep 5

echo ""
echo "f) Status check"
cat /dev/local/metronome
sleep 5

echo ""
echo "g) Set to 200 bpm 5/4"
echo set 200 5 4 > /dev/local/metronome
sleep 5


echo ""
echo "h) Status check"
cat /dev/local/metronome
sleep 5

echo ""
echo "i) Stop metronome"
echo stop > /dev/local/metronome
sleep 5

echo ""
echo "j) Start again"
echo start > /dev/local/metronome
sleep 5

echo ""
echo "k) Status again"
cat /dev/local/metronome
sleep 5

echo ""
echo "l) Stop again"
echo stop > /dev/local/metronome
sleep 5

echo ""
echo "m) Stop again (duplicate)"
echo stop > /dev/local/metronome
sleep 5

echo ""
echo "n) Start again"
echo start > /dev/local/metronome
sleep 5

echo ""
echo "o) Pause for 3 seconds"
echo pause 3 > /dev/local/metronome
#sleep 2

echo ""
echo "p) Status check"
cat /dev/local/metronome
sleep 5

echo ""
echo "q) Invalid pause (10)"
echo pause 10 > /dev/local/metronome


echo ""
echo "r) Invalid command"
echo bogus > /dev/local/metronome
sleep 5

echo ""
echo "s) Invalid write to help"
echo Writes-Not-Allowed > /dev/local/metronome-help
sleep 5

echo ""
echo "t) Quit"
echo quit > /dev/local/metronome
wait $PID
