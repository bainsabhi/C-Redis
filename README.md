# Redis (C implementation)

A toy Redis-compatible server written in C. Speaks a subset of the
**RESP** wire protocol and handles multiple clients concurrently using
`pthread`s created using TDD (Test-driven-development)

## Commands implemented

| Command | Behavior |
|---|---|
| `PING` | replies `+PONG\r\n` |
| `ECHO <msg>` | replies with `<msg>` as a RESP bulk string |
| `SET <key> <value>` | stores the pair, replies `+OK\r\n` |
| `GET <key>` | replies with the stored value (bulk string) or `$-1\r\n` if missing |

Commands are case-insensitive (`PING`, `ping`, `Ping` all work).

## Build & run

```bash
./build.sh           # produces ./redis
./redis              # listens on 127.0.0.1:6379
```

## Try it out

In another terminal:

```bash
redis-cli ping
# PONG

redis-cli set foo bar
# OK

redis-cli get foo
# "bar"

redis-cli get nope
# (nil)
```

Multiple clients can connect simultaneously — each gets its own
`pthread` worker.

## Project layout

```
.
├── src/
│   └── main.c          # the entire server
├── tests/              # CUnit-based local test suite
│   ├── Makefile
│   ├── README.md       # how the tests are wired up
│   ├── test_helpers.[ch]
│   └── test_stage[1-5]_*.c
├── build.sh            # one-line compile script
└── .gitignore
```

## Tests

A CUnit test suite lives in `tests/`. Each "stage" corresponds to a
chunk of functionality, and each has its own test binary that forks
its own copy of the server, runs assertions over TCP, then shuts the
server down.

```bash
cd tests
make all          # build and run every stage
make stage5       # run a single stage
make clean        # delete binaries
```

`tests/README.md` walks through how the test infrastructure is set up
in detail — useful if you're new to CUnit or want to add stage 6+.

Prerequisites:
- `clang` (or `gcc` — adjust `Makefile` if needed)
- `cunit` (e.g. `brew install cunit`)
- `redis-cli` is handy for manual testing (`brew install redis`)

## Architecture notes

- One listening TCP socket on port 6379.
- For each accepted client, the main thread spawns a `pthread`
  running the recv → parse → dispatch loop.
- Shared in-memory key-value store at file scope: a flat array of
  `Slot` structs (fixed-size key + value buffers + `in_use` flag).
- RESP requests are parsed inline via `strtol` and pointer arithmetic
  into the recv buffer — no separate parser module.

### Known limitations / future work

- No mutex around the store yet. Concurrent SETs to the same slot
  could race; the official tester doesn't probe this, but it's the
  next obvious correctness win.
- Linear scan for both the empty-slot search (SET) and the key
  lookup (GET). Fine for small N; will be replaced by a hashmap later.
- No persistence (RDB), no replication. These are
  staged additions.
- Pipelined commands (multiple commands in one TCP packet) only
  process the first one — the rest of the buffer is discarded on
  the next `recv`. The Codecrafters tester doesn't pipeline in
  early stages, but this is a real bug to fix later.
