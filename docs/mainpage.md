# Pulse

Pulse is a Unix command orchestrator written in C++20. It organizes commands
into waves, sequential command sequences, and parallel branches.

## Current status

The development version currently provides:
- a `.pulse` file parser;
- a structural validator;
- the non-executing `pulse check` command.

Local and remote execution are not yet implemented.

## Check a plan

```sh
pulse check deploy.pulse
```

The command loads the file, parses its syntax, checks structural invariants,
and displays a summary. It rejects commands that invoke Pulse itself, but does
not guarantee detection of every possible shell invocation. It runs no commands.

## Plan syntax

```text
apt update ++ apt upgrade -y <<< web1, web2
systemctl restart nginx <<< web1, web2
uptime // free -h <<< @production
git pull ++ make -j 8
```

- `++` chains commands within the same sequence.
- `//` starts a parallel sequence in the same wave.
- `<<<` applies the targets to every sequence in the wave.
- Without `<<<`, the target is the local machine.
- A non-empty, non-comment physical line forms a wave.

## Exit codes

- `0`: the plan is syntactically and structurally valid.
- `1`: the plan contains a syntax or structural error.
- `2`: a usage error occurred or the file could not be read.

## Security and limitations

`pulse check` never executes the contents of the file. Structural validation
does not check machine availability, resolve SSH aliases, or load groups from
configuration yet.

## API C++

The public interfaces of the parser, plan model, and validator are documented
in the API sections.
