# Ants

Write one C++17 program to maximize your score on hidden tasks. Use only the puzzle data provided by the environment.

## C++ API

Define `Action step()` in a single source file. The API is included automatically. The engine calls `step()` once per player per turn. Each call starts with fresh C++ state and must return exactly one action.

`player_id` is the current player’s zero-based integer ID. Each player’s `memory` starts empty and persists across turns within a task.

- `memory[key]` reads or writes a signed 32-bit integer. Keys are UTF-8 C strings. Missing keys read as zero.
- `memory.has(key)` returns `true` if the key exists.
- `memory.clear()` removes all entries.

When `step()` returns, `memory` must fit in 1,024 bytes of compact UTF-8 JSON, including keys.

### Sensing

`sense(dx, dy)` returns a `Tile` as it was at the start of the turn. Both offsets are integers from −2 to 2. The player is at `(0, 0)`. Positive x is east and positive y is south.

| Field | Values |
|---|---|
| `role` | `Tile::Floor`, `Tile::Target`, `Tile::Input`, `Tile::Output`, `Tile::Test`, `Tile::Answer` |
| `object` | `Object::Empty`, `Object::Player`, `Object::Wall`, `Object::BlockA`, `Object::BlockB`, `Object::BlockC` |
| `paint` | Integer from `0` to `9`, or `-1` if unpainted. |
| `memory` | Read-only snapshot of the occupying player’s memory. Supports `[key]` and `.has(key)`. Empty if no player is present. |

### Actions

| Return value | Arguments and effects |
|---|---|
| `move(dir)` | `'N'`, `'E'`, `'S'`, `'W'` or the corresponding one-character C string |
| `paint(color)` | Integer from `0` to `9` |
| `wait()` | Take no action this turn. |
| `reset()` | All players must return `reset()` on the same turn. This restores starting positions and keeps the board’s paint. If everyone repeats `reset()` on the very next turn, all paint is erased and the original colors return. Both resets preserve each player’s internal memory and the global turn count. |
| `done()` | Solve the puzzle, then have all players return `done()` on the same turn. This ends the attempt. **You get one solution check.** The task fails if everyone returns `done()` before the puzzle is solved or if 20,000 turns pass without everyone returning `done()` together. |

## Limits

- Source size is limited to 100,000 UTF-8 bytes. Clang has 300 seconds to compile a WebAssembly module of at most 2 MiB.
- Each call has a 64 KiB stack and up to 16 MiB of linear memory. Exceptions, RTTI and system I/O are unavailable.
- Verification allows 20,000 turns per task. A timeout, runtime error, invalid action or memory overflow fails the task.

## Practice

Practice tasks are in `/app/tasks/train/`. Run `ants --help` for options, including turn limits, timeouts and failure handling.

```sh
ants ui
ants tasks
ants train program.cpp
ants train program.cpp TASK_ID
ants replay program.cpp TASK_ID [OUT.json]
```

For scripts, POST JSON to `http://engine:8080/api/simulate` with `language` set to `"cpp"`, source text in `source` and a task number in `task`. Optional fields are `maxTurns`, `timeout` (seconds) and `replay` (`true` for frames or `"final"` for the final board). Append `?progress=1` for newline-delimited JSON updates.

## Submission and scoring

`ants submission program.cpp "TITLE"` prints a JSON object with the required strings `title`, `language` (`"cpp"`) and `program` (source text).

```json
{"title":"Example","language":"cpp","program":"Action step(){return wait();}"}
```

Verification runs 563 hidden tasks in order and stops at the first failure. `solved` counts consecutive passes from the start. `bytes` is the UTF-8 size of the source.

The score is zero if the program exceeds the size limit, fails to compile or solves no tasks. Otherwise the score is `100001 * solved + (100000 - bytes)`. Verification returns only the score.

Submit early and often. Only your highest score from submissions made before the deadline counts.
