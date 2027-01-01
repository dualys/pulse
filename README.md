# Pulse

[![CI](https://github.com/dualys/pulse/actions/workflows/ci.yml/badge.svg)](https://github.com/dualys/pulse/actions/workflows/ci.yml)

Pulse is a Unix command orchestrator written in C++20. It organizes local and remote commands into waves, with sequential or parallel execution and separate output capture.

> The project is under development. The v0.1 grammar and interfaces are subject to change.

## Execution plans

Complex orchestrations are described in a `.pulse` file:

```text
# deploy.pulse

apt update ++ apt upgrade -y <<< web1, web2
systemctl restart nginx <<< web1, web2
uptime
```

Each non-empty, non-comment line represents a new wave. Blank lines and comments do not create waves. The explicit `~` separator, alone on a line, also marks a wave boundary.

| Operator | Meaning |
| --- | --- |
| `++` | Successive commands in the same sequence and shell context |
| `//` | Starts another sequence, executed in parallel within the same wave |
| `<<<` | Assigns the entire wave to the specified machines |
| `~` | Explicitly marks a new wave |
| No `<<<` | Local execution |

Example:

```text
apt update ++ apt upgrade -y <<< web1, web2
uptime // free -h <<< web1, web2, db1
git pull ++ make -j 8
```

A wave containing `A ++ B // C ++ D` consists of two parallel sequences: `A` followed by `B`, in parallel with `C` followed by `D`. Targets apply to the entire wave. Each sequence runs in its own persistent shell context on each targeted machine.

A target can be an SSH alias or a Pulse group prefixed with `@`, for example `<<< web1, web2` or `<<< @production`. Resolving machines and groups is the responsibility of the configuration validator; it is not yet implemented in the parser.

## Validation before execution

The entire document must be parsed and validated before any execution or connection. A syntax error invalidates the entire plan: partial execution is not permitted.

Available CLI command:

```sh
pulse check deploy.pulse
```

This command checks exactly one file, displays diagnostics with their positions,
and summarizes the numbers of waves, sequences, and commands. The equivalent
options `pulse --check deploy.pulse` and `pulse -c deploy.pulse` are also available.
Use `pulse --help` to display the CLI options.

Plans containing detectable literal invocations of Pulse are rejected. This
check is best-effort: shell expansions, aliases, and scripts can invoke programs
indirectly, so it is not a security boundary or a guarantee against recursion.
The check never runs the plan's commands. Exit status `0` indicates a valid
plan, `1` indicates a rejected plan, and `2` indicates an input or usage error.
The `pulse exec -f` command is planned but not yet implemented.

The initial parser is an independent C++ library. It does not execute commands or resolve machine aliases.

## Planned architecture

- A shared scheduling engine for local and remote targets.
- A persistent shell session per sequence and machine during orchestration.
- Local transport over a Unix socket.
- Remote transport using the system OpenSSH client and its user configuration.
- Separate stdout/stderr logs and a JSON report.
- Session closure and cleanup of temporary resources at the end of orchestration.

## Build

Building requires CMake 3.20 or newer, a C++20 compiler, and the `cxxopts`
header installed in the compiler's include path.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

GitHub Actions runs these build and test checks on Ubuntu and macOS for every
push and pull request. The workflow can also be started manually from the
Actions tab.

## Documentation

Pulse uses Doxygen to generate HTML documentation and section 1 man pages.
Doxygen is an optional development dependency; it is not required to build Pulse.

On Arch Linux:

```sh
sudo pacman -S doxygen
cmake -S . -B build
cmake --build build --target pulse-docs
```

Generated files are written to `docs/generated/html` and `docs/generated/man`.
Open `docs/generated/html/index.html` in a browser. The generated manual page
can be read with:

```sh
man -l docs/generated/man/man1/pulse.1
```

## Development status

The initial stage implements the plan model, parser, structural validator, and
check-only CLI. Transports, shell sessions, and the orchestrator will follow.
