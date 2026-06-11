\# QNX Metronome Resource Manager



A QNX Neutrino resource manager written in C that exposes a device-style metronome interface through `/dev/local/metronome` and a help endpoint through `/dev/local/metronome-help`.



The project demonstrates QNX resource-manager programming, POSIX threads, mutex-protected shared state, QNX pulses, and command handling through device read/write operations.



\## Features



\* Exposes a metronome control device at `/dev/local/metronome`

\* Exposes a read-only help device at `/dev/local/metronome-help`

\* Runs the metronome output in a dedicated POSIX worker thread

\* Uses `pthread\_mutex\_t` to protect shared state such as BPM, time signature, pause status, running status, and quit status

\* Supports QNX pulses for pause and graceful quit handling

\* Supports device-style commands through write handlers:



&#x20; \* `start`

&#x20; \* `stop`

&#x20; \* `pause \[1-9]`

&#x20; \* `set <bpm> <top> <bottom>`

&#x20; \* `quit`

\* Supports common time signatures:



&#x20; \* `2/4`

&#x20; \* `3/4`

&#x20; \* `4/4`

&#x20; \* `5/4`

&#x20; \* `3/8`

&#x20; \* `6/8`

&#x20; \* `9/8`

&#x20; \* `12/8`

\* Provides graceful cleanup for the metronome thread, mutex, resource-manager attachments, connection ID, and dispatcher



\## Technologies Used



\* C

\* QNX Neutrino

\* QNX Resource Manager API

\* POSIX threads

\* Mutex synchronization

\* QNX pulses

\* Device-style read/write command handling



\## Build



This project is intended to be built in a QNX Neutrino development environment.



```bash

qcc -Wall -Wextra -o metronome metronome.c -lpthread

```



\## Run



```bash

./metronome <bpm> <time-signature-top> <time-signature-bottom>

```



Example:



```bash

./metronome 120 4 4

```



\## Commands



Commands are sent by writing to `/dev/local/metronome`.



```bash

echo "pause 3" > /dev/local/metronome

echo "set 100 3 4" > /dev/local/metronome

echo "stop" > /dev/local/metronome

echo "start" > /dev/local/metronome

echo "quit" > /dev/local/metronome

```



\## What This Project Demonstrates



This project demonstrates practical experience with QNX resource-manager design, POSIX-threaded worker logic, mutex-based shared-state synchronization, QNX pulse handling, device-style command interfaces, real-time-style timing behavior, graceful shutdown and cleanup, and structured C programming for embedded/RTOS-style systems.

::: 



