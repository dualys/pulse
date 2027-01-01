# Pulse v0.1 — Working specification

**Status:** design in progress, interfaces not yet stable<br>
**Language:** C++20<br>
**Build:** CMake<br>
**Target systems:** Unix/POSIX (Linux, FreeBSD, and compatible systems)

## 1. Objective

Pulse is a Unix command orchestrator. It builds a plan composed of waves, executes sequences locally or across multiple machines, captures streams, and produces a report. Pulse is standalone; NOX may eventually become an optional backend, without being a required dependency.

## 2. Plan format

Orchestrations are described in `.pulse` text files. Example:

```text
# deploy.pulse

apt update ++ apt upgrade -y <<< web1, web2
systemctl restart nginx <<< web1, web2
uptime // free -h <<< web1, web2, db1
git pull ++ make -j 8
~
systemctl status nginx <<< @production
```

### 2.1 Operators

| Operator | Semantics |
|---|---|
| `++` | Adds a command to the current sequence. Commands in that sequence run successively in the same shell context. |
| `//` | Ends the current sequence and starts another in the same wave. Sequences in a wave can run in parallel. |
| `<<<` | Assigns the entire wave to the list of machines that follows. |
| `~` | Explicitly marks a wave boundary when it appears alone on a line. |

Each non-empty, non-comment physical line represents a wave. Blank lines and full-line comments (with `#` as the first non-whitespace character) are ignored and do not create waves. A line containing only `~` is an explicit boundary; it does not create an empty wave. Lines are not concatenated implicitly.

A `~` within a command is ordinary shell text, for example `echo ~/src`.

### 2.2 Targets

The `<<<` clause is optional. When absent, the wave targets the local machine. When present, it applies to all sequences in the wave.

Targets are comma-separated and can be:
- an SSH alias, for example `web1` or `admin@192.0.2.10`;
- a Pulse group, prefixed with `@`, for example `@production`.

Resolving groups and aliases is a validation step separate from parsing. Pulse must be able to reuse the user's OpenSSH configuration (`~/.ssh/config`) for remote connections.

Lexical rules applied by the v0.1 parser:
- Pulse operators are recognized only outside single- or double-quoted strings and when not escaped.
- Command text is preserved for the shell; the parser does not attempt to validate shell syntax.
- Group names start with `@` and contain only letters, digits, `_`, `-`, or `.`.
- An SSH destination accepts an alias/hostname or the form `user@host`. Bracketed IPv6 literals are accepted in the form `user@[2001:db8::1]`.
- Empty entries, targets starting with `-`, incomplete brackets, and duplicates are rejected.
- DNS resolution, actual host validity, ports, SSH aliases, and group existence remain outside the parser's scope.

Parsing errors invalidate the entire document. The result then contains no usable waves.

### 2.3 Combined semantics

`A ++ B // C ++ D` represents two parallel sequences:
- sequence 1: A followed by B;
- sequence 2: C followed by D.

All sequences run on each machine targeted by the wave. The next wave waits for all executions in the current wave to finish.

Commands are passed to a persistent shell context; Pulse must not arbitrarily impose `/bin/sh`. The shell and session startup details must be determined by the transport and the user's environment. Handling of interactive sessions and PTYs remains to be specified.

## 3. Pre-execution validation

The entire file must be parsed and validated before any execution or connection. An error invalidates the entire plan: no commands may be executed partially.

CLI commands:
- `pulse check <file.pulse>`: parse and validate without executing;
- `pulse exec -f <file.pulse>`: validate completely, then execute (planned).

Validation consists of several levels:
1. lexical and syntax analysis;
2. structural validation of the plan;
3. resolution of aliases and groups in the configuration;
4. consistency checks for options and targets.

The structural validator checks, among other things, that a plan contains at least
one wave, that each wave contains sequences, and that each sequence contains
non-empty commands. It also checks consistency between the presence of a target
clause and the target list, as well as the absence of duplicates.
It does not resolve SSH aliases, check the network, or load groups from a
configuration file yet.

The parser and validator must not open connections or launch processes.
The `pulse check` command performs both steps without executing the plan. It
rejects commands that invoke Pulse itself, but does not guarantee detection of
every possible shell invocation.

## 4. Sessions and transports

Pulse uses a common session model and two transports:
- local: Unix socket;
- remote: system OpenSSH client.

Shell sessions persist throughout orchestration and are closed at the end. Parallel sequences must have independent execution contexts so they do not compete for the same shell. The exact strategy for reusing contexts between waves must be specified before the runtime is implemented.

No remote Pulse agent is required in v0.1. If an SSH connection is lost, Pulse cannot guarantee continued supervision or immediate termination of a remote process; this behavior must be documented.

## 5. Capture and reporting

Each execution has separate stdout and stderr streams, written to files and readable concurrently by the interface. The JSON report references the logs instead of embedding potentially large outputs.

Logical structure:

```text
<pulse-session-root>/
├── stdout/<session-id>/<execution-id>.log
├── stderr/<session-id>/<execution-id>.log
└── reports/<session-id>/report.json
```

Without `--keep`, temporary data is cleaned up after the results view is closed. With `--keep`, logs and the report are retained. Directory and file permissions must be restrictive.

The report contains at least the session identifier, waves, commands, targets, timestamps, durations, statuses, exit codes, and transport errors.

## 6. Execution options

Proposed options:
- `--parallel N`: global limit on concurrent executions;
- `--connect-limit N`: limit on concurrent connections;
- `--timeout SEC`: maximum execution time;
- `--keep`: retain logs and the report;
- `--stop-on-failure`: stop launching subsequent jobs after a failure and request that active jobs stop according to a grace policy.

The number of commands and machines may exceed the concurrency limit; the scheduler must apply limits to actual executions, not just to the number of lines.

## 7. Configuration

The selected format is a simple `pulse.conf` file, based on an extended INI format that is easy to read and parse. Pulse groups can reference OpenSSH aliases. The detailed configuration structure remains to be defined.

Illustrative example:

```ini
[global]
parallel = 10
connect_limit = 5
timeout = 120

[group.production]
machines = web1, web2, db1
```

## 8. Software architecture

Proposed components:
- `cli`: options and commands;
- `plan`: model, lexer, and parser;
- `validation`: structural validation and target resolution;
- `runtime`: orchestrator, scheduler, and session lifecycle;
- `transport`: Unix socket and OpenSSH;
- `capture`: stdout/stderr;
- `report`: JSON report;
- `ui`: execution monitoring and multi-terminal view.

The parser must remain independent of transports, configuration, and execution.

## 9. Implementation status

The initial code provides:
- the `ExecutionPlan`, `Wave`, `Sequence`, and `Command` structures;
- a C++20 parser for plan files;
- initial unit tests;
- a CMake target to build the library and run the tests.

Machine resolution, configuration validation, the runtime, transports, and the complete CLI are not yet implemented.
