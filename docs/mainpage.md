# Pulse

Pulse is a Unix command orchestrator written in C++20. It organizes commands into waves, sequential command sequences, and parallel branches.

## Current status

The development version currently provides:
- a `.pulse` file parser;
- a structural validator;
- the non-executing `pulse check` command;
- a parser for named target groups;
- a target resolver that expands groups and classifies local and SSH destinations.

Local and remote command execution are not implemented.

## Check a plan

```sh
pulse check deploy.pulse
```

The command parses the plan, checks structural invariants, and displays a summary. It runs no commands.

## Target configuration

The initial configuration format uses group sections:

```ini
[group production]
targets = web1, web2
```

A plan can refer to this group with `<<< @production`. Group expansion preserves declaration order and rejects unknown groups and duplicate destinations after expansion.

The configuration parser and resolver are currently exposed through the `pulse_targets` C++ library. They are not yet integrated into the CLI. They do not read OpenSSH configuration, resolve DNS, open connections, or execute commands.

## Plan syntax

```text
apt update ++ apt upgrade -y <<< web1, web2
systemctl restart nginx <<< web1, web2
uptime // free -h <<< @production
git pull ++ make -j 8
```

- `++` chains commands within the same sequence.
- `//` starts a parallel sequence in the same wave.
- `<<<` applies targets to every sequence in the wave.
- Without `<<<`, the target is the local machine.
- A non-empty, non-comment physical line forms a wave.

## Exit codes

- `0`: the plan is syntactically and structurally valid.
- `1`: the plan contains a syntax or structural error.
- `2`: a usage error occurred or the file could not be read.

## Security and limitations

`pulse check` never executes the contents of a plan. The target resolver performs no network access and does not verify host availability or SSH configuration.
