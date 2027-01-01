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

A wave containing `A ++ B // C ++ D` consists of two parallel sequences: `A` followed by `B`, in parallel with `C` followed by `D`. Targets apply to the entire wave.

## Target configuration

Pulse's initial target configuration format defines named groups of SSH destinations. Save the file as `pulse.conf`:

```ini
[group production]
targets = web1, web2

[group database]
targets = db1
```

Use a group in a plan by prefixing its name with `@`:

```text
systemctl restart nginx <<< @production
pg_isready <<< @database
uptime
```

Group expansion preserves declaration order. Direct SSH destinations and group references can be combined, but duplicate destinations after expansion are rejected. A wave without an explicit `<<<` clause resolves to the local target.

The `pulse check` command validates targets as well as plan structure. Pass a configuration file explicitly with `--config`:

```sh
pulse check deploy.pulse --config pulse.conf
```

Without `--config`, Pulse reads `$HOME/.config/pulse/config`. A missing default file means no groups are configured; an explicitly requested missing file is an input error. Configuration loading is local and does not read OpenSSH configuration, resolve DNS, connect to hosts, or execute commands. Direct destination names are preserved for a future transport layer.

## Validation before execution

The entire document must be parsed and validated before any execution or connection. A syntax error invalidates the plan: partial execution is not permitted.

Available CLI command:

```sh
pulse check deploy.pulse
```

The command checks exactly one file, displays diagnostics with their positions, and summarizes the number of waves, sequences, and commands. The equivalent options `pulse --check deploy.pulse` and `pulse -c deploy.pulse` are also available. Use `pulse --help` to display the CLI options.

Plans containing detectable literal invocations of Pulse are rejected. This check is best-effort: shell expansions, aliases, and scripts can invoke programs indirectly, so it is not a security boundary or a guarantee against recursion. The check never runs the plan's commands.

Exit status `0` indicates a valid plan, `1` indicates a rejected plan, and `2` indicates an input or usage error. The `pulse exec -f` command is planned but not yet implemented.

Directory inputs are rejected with exit status `2` and a stable directory-specific diagnostic. Other filesystem errors also return `2`; their underlying system error text can vary by operating system and filesystem.

## Build

Building requires CMake 3.20 or newer, a C++20 compiler, and the `cxxopts` header installed in the compiler's include path.

```sh
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

DragonFly BSD's base GCC 8.3 does not provide the required C++20 standard-library APIs. Install `gcc13` from DPorts and use its compiler with a fresh build directory:

```sh
pkg install -y gcc13
cmake -S . -B build-gcc13 -DCMAKE_CXX_COMPILER=/usr/local/bin/g++13
cmake --build build-gcc13
ctest --test-dir build-gcc13 --output-on-failure
```

GitHub Actions runs build and test checks on Ubuntu and macOS for every push and pull request, and VM-backed checks on FreeBSD, OpenBSD, NetBSD, and DragonFly BSD. Native filesystem error text can vary by platform as described above.

## Documentation

Pulse uses Doxygen to generate HTML documentation and section 1 man pages. Doxygen is an optional development dependency.

On Arch Linux:

```sh
sudo pacman -S doxygen
cmake -S . -B build
cmake --build build --target pulse-docs
```

Generated files are written to `docs/generated/html` and `docs/generated/man`. Open `docs/generated/html/index.html` in a browser. The generated manual page can be read with:

```sh
man -l docs/generated/man/man1/pulse.1
```

## Development status

The current development version includes the plan model, parser, structural validator, check-only CLI, target configuration parser and loader, and target group resolver. Execution transports, persistent shell sessions, and orchestration are not implemented.
