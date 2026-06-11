# QNX Metronome Resource Manager

A QNX Neutrino resource manager written in C that exposes a device-style metronome interface through `/dev/local/metronome` and a help endpoint through `/dev/local/metronome-help`.

The project demonstrates QNX resource-manager programming, POSIX threads, mutex-protected shared state, QNX pulses, and command handling through device read/write operations.

## Features

- Exposes a metronome control device at `/dev/local/metronome`
- Exposes a read-only help device at `/dev/local/metronome-help`
- Runs the metronome output in a dedicated POSIX worker thread
- Uses `pthread_mutex_t` to protect shared state such as BPM, time signature, pause status, running status, and quit status
- Supports QNX pulses for pause and graceful quit handling
- Supports device-style commands through write handlers:
  - `start`
  - `stop`
  - `pause [1-9]`
  - `set <bpm> <top> <bottom>`
  - `quit`
- Supports common time signatures:
  - `2/4`
  - `3/4`
  - `4/4`
  - `5/4`
  - `3/8`
  - `6/8`
  - `9/8`
  - `12/8`
- Provides graceful cleanup for the metronome thread, mutex, resource-manager attachments, connection ID, and dispatcher

## Technologies Used

- C
- QNX Neutrino
- QNX Resource Manager API
- POSIX threads
- Mutex synchronization
- QNX pulses
- Device-style read/write command handling

## Project Structure

```text
.
├── metronome.c
└── README.md
```

> If your source file has a different name, update the build command accordingly.

## Build

This project is intended to be built in a QNX Neutrino development environment.

```bash
qcc -Wall -Wextra -o metronome metronome.c -lpthread
```

## Run

The program expects three command-line arguments:

```bash
./metronome <bpm> <time-signature-top> <time-signature-bottom>
```

Example:

```bash
./metronome 120 4 4
```

This starts the metronome with:

- 120 beats per minute
- 4/4 time signature

## Device Endpoints

After the program starts successfully, it creates two device endpoints:

```text
/dev/local/metronome
/dev/local/metronome-help
```

## Read Metronome Status

```bash
cat /dev/local/metronome
```

Example output:

```text
[metronome: 120 beats/min, time signature 4/4, secs-per- interval: 0.50, nanoSecs: 500000000]
```

## Read Help Text

```bash
cat /dev/local/metronome-help
```

The help endpoint displays supported commands and usage information.

## Commands

Commands are sent by writing to `/dev/local/metronome`.

### Pause

Pause the metronome for 1 to 9 seconds:

```bash
echo "pause 3" > /dev/local/metronome
```

### Change BPM and Time Signature

```bash
echo "set 100 3 4" > /dev/local/metronome
```

This changes the metronome to 100 BPM and 3/4 time.

### Stop

```bash
echo "stop" > /dev/local/metronome
```

### Start

```bash
echo "start" > /dev/local/metronome
```

### Quit

```bash
echo "quit" > /dev/local/metronome
```

The quit command sends a QNX pulse to request shutdown, stops the metronome thread, joins the thread, destroys the mutex, detaches resource-manager endpoints, connection ID, and dispatcher.

## Supported Time Signatures

The program validates time signatures against the following supported patterns:

| Time Signature | Pattern |
|---|---|
| 2/4 | `|1&2&` |
| 3/4 | `|1&2&3&` |
| 4/4 | `|1&2&3&4&` |
| 5/4 | `|1&2&3&4-5-` |
| 3/8 | `|1-2-3-` |
| 6/8 | `|1&a2&a` |
| 9/8 | `|1&a2&a3&a` |
| 12/8 | `|1&a2&a3&a4&a` |

## Implementation Notes

The program maintains a shared metronome state structure containing:

- BPM
- Time signature
- Running status
- Pause duration
- Quit flag
- Pattern resume index
- Mutex lock

A POSIX worker thread generates metronome output based on the selected time signature pattern. The resource-manager write handler processes user commands and updates shared state under mutex protection. QNX pulses are used for pause and quit events so that the dispatcher can handle control events cleanly.

## Error Handling

Invalid commands are rejected with an error message:

```text
Error – <command> is not a valid command
```

Invalid time signatures are rejected during the `set` command, and the previous valid configuration is preserved.

## What This Project Demonstrates

This project demonstrates practical experience with:

- QNX resource-manager design
- POSIX-threaded worker logic
- Mutex-based shared-state synchronization
- QNX pulse handling
- Device-style command interfaces
- Real-time-style timing behavior
- Graceful shutdown and cleanup
- Structured C programming for embedded/RTOS-style systems

## Notes

This project was developed as a QNX Neutrino systems programming assignment and adapted as a portfolio project to demonstrate resource-manager, threading, synchronization, and command-handling concepts.
