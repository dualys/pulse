# Test contracts for configuration loading and target resolution

These tests define behavior for configuration loading and CLI integration that are
not implemented yet. They intentionally remain executable before those features
exist: the loader test reports a named failure when its public header is absent,
and each CLI contract is a separately named CTest case with its required exit code.

## Expected configuration loader API

The loader tests expect a public header named `pulse/config/loader.hpp` that
declares the following function in `pulse::config`:

```cpp
[[nodiscard]] ConfigResult load(std::optional<std::filesystem::path> path);
```

An engaged path selects an explicit configuration file. A missing explicit file,
directory, unreadable file, malformed document, invalid destination, duplicate
group, or duplicate target is an error. An empty explicit file is a valid empty
configuration. Parse and loading failures must not expose partially loaded groups.
CRLF input and paths containing spaces are supported.

For `std::nullopt`, the default file is `$HOME/.config/pulse/config`. A missing
default file returns a valid empty configuration. An unset, empty, non-directory,
or inaccessible `HOME` is an error. Loader operations must be local and must not
execute commands or access the network.

The tests use an isolated temporary `HOME` and restore the original process
environment afterward. Permission-denied cases first verify that the effective
user cannot access the fixture; when run with privileges that bypass the mode
bits, the test prints a skip reason instead of claiming to have tested denial.

## Safety probe limits

CLI tests place an `ssh` marker wrapper first on `PATH` and assert it is not
invoked. They also check that marker files named by plan commands are not
created, including when config loading or resolution fails. These deterministic
checks cover command execution and ordinary `ssh` command lookup; they cannot
prove the absence of every possible direct network syscall or an implementation
that bypasses `PATH` with an absolute executable path.