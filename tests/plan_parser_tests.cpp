#include "pulse/plan/parser.hpp"
#include "pulse/plan/validator.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

namespace {
    void require(const bool condition, const char *message) {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }
}

int main() {
    using pulse::plan::parse;

    {
        const auto result = parse(
            "# deploy\n"
            "apt update ++ apt upgrade -y <<< web1, web2\n"
            "uptime // free -h <<< @production\n"
            "git pull ++ make -j 8\n"
            "~\n"
            "systemctl status nginx <<< admin@[2001:db8::1]\n");
        require(result.ok(), "valid plan parses");
        require(result.plan.waves.size() == 4, "non-empty command lines create waves");
        require(result.plan.waves[0].sequences.size() == 1, "++ stays in one sequence");
        require(result.plan.waves[0].sequences[0].commands.size() == 2,
                "++ creates two sequential commands");
        require(result.plan.waves[0].targets.size() == 2, "multiple targets parse");
        require(result.plan.waves[1].sequences.size() == 2, "// creates parallel sequences");
        require(result.plan.waves[1].targets[0] == "@production", "group target is preserved");
        require(!result.plan.waves[2].has_explicit_targets, "missing target means local");
        require(result.plan.waves[3].targets[0] == "admin@[2001:db8::1]",
                "bracketed IPv6 SSH destination is accepted");
    }

    {
        const auto result = parse(
            "# comment\n"
            "\n"
            "echo 'a ++ b' // printf \"x <<< y\" <<< host1\n"
            "echo ~/src\n"
            "printf escaped\\ //literal\n"
            "whoami # inline text is passed to the shell\n");
        require(result.ok(), "quoted and ordinary shell syntax is preserved");
        require(result.plan.waves.size() == 4, "comments and blank lines are ignored");
        require(result.plan.waves[0].sequences.size() == 2,
                "operators inside quotes do not split commands");
        require(result.plan.waves[0].sequences[0].commands[0].text == "echo 'a ++ b'",
                "quoted command text is preserved");
        require(result.plan.waves[1].sequences[0].commands[0].text == "echo ~/src",
                "tilde remains command text");
    }

    {
        const auto result = parse(R"(echo one \++ two \// echo three)");
        require(result.ok(), "escaped operators remain part of shell command text");
        require(result.plan.waves.size() == 1, "escaped operators do not create waves");
        require(result.plan.waves[0].sequences.size() == 1,
                "escaped operators do not split parallel sequences");
    }

    {
        const auto result = parse("first command ++ second command <<< host-a, host-b");
        require(result.ok(), "source locations can be inspected on valid commands");
        require(result.plan.waves[0].sequences[0].commands[0].location.line == 1,
                "command source line is retained");
        require(result.plan.waves[0].sequences[0].commands[1].location.column > 1,
                "second command source column is retained");
    }

    {
        const auto result = parse("uptime <<< host-a, invalid/host");
        require(!result.ok(), "invalid target is rejected");
        require(result.errors.front().location.column == 20,
                "target diagnostics point to the target entry");
    }

    {
        const auto result = parse("echo one ++ echo two\r\nwhoami");
        require(result.ok(), "CRLF input and a final line without newline are accepted");
        require(result.plan.waves.size() == 2, "CRLF line endings preserve wave boundaries");
    }

    {
        const auto result = parse("");
        require(result.ok(), "empty input is syntactically valid");
        require(result.plan.waves.empty(), "empty input produces an empty plan");
    }

    const auto expect_invalid = [&](const std::string &source, const char *message) {
        const auto result = parse(source);
        require(!result.ok(), message);
        require(result.plan.waves.empty(), "invalid document never returns partial plan");
        require(!result.errors.empty(), "invalid document reports diagnostics");
    };

    expect_invalid("echo ok ++\n", "trailing ++ is rejected");
    expect_invalid("++ echo ok\n", "leading ++ is rejected");
    expect_invalid("echo one ++ ++ echo two\n", "consecutive ++ is rejected");
    expect_invalid("echo one //\n", "trailing // is rejected");
    expect_invalid("echo one // // echo two\n", "consecutive // is rejected");
    expect_invalid("<<< web1\n", "target clause without command is rejected");
    expect_invalid("uptime <<<\n", "empty target list is rejected");
    expect_invalid("uptime <<< web1, , db1\n", "empty target entry is rejected");
    expect_invalid("uptime <<< web1, web1\n", "duplicate target is rejected");
    expect_invalid("uptime <<< -oProxyCommand=bad\n", "option-like target is rejected");
    expect_invalid("uptime <<< web[1]\n", "partial target brackets are rejected");
    expect_invalid("uptime <<< web[]\n", "empty bracketed host is rejected");
    expect_invalid("uptime <<< user@[abc]\n", "bracketed host without IPv6 separator is rejected");
    expect_invalid("uptime <<< user@@host\n", "multiple user separators are rejected");
    expect_invalid("uptime <<< @bad/group\n", "group names reject path separators");
    expect_invalid("uptime <<< @prod-é\n", "group references use the same ASCII name grammar");
    expect_invalid("uptime <<< web1 <<< web2\n", "second target clause is rejected");
    expect_invalid("echo 'unterminated\n", "unterminated quote is rejected");
    expect_invalid("echo trailing\\\n", "trailing escape is rejected");
    expect_invalid(std::string("uptime <<< host") + '\x01' + "name\n",
                   "control characters in SSH destinations are rejected");

    expect_invalid("pulse check nested.pulse\n", "direct recursive invocation is rejected");
    expect_invalid("/usr/bin/pulse check nested.pulse\n", "path to pulse is rejected");
    expect_invalid("'./pulse' check nested.pulse\n", "quoted executable is rejected");
    expect_invalid("echo ok ++ pulse check nested.pulse\n", "later sequence command is checked");
    expect_invalid("echo ok // pulse check nested.pulse\n", "parallel sequence command is checked");
    expect_invalid("echo ok; pulse check nested.pulse\n", "shell command after separator is checked");
    expect_invalid("echo ok | pulse check nested.pulse\n", "shell pipeline is checked");
    expect_invalid("env FOO=bar pulse check nested.pulse\n", "env-wrapped invocation is rejected");
    expect_invalid("sudo -u root pulse check nested.pulse\n", "sudo option arguments are skipped");
    expect_invalid("/usr/bin/env -u NAME pulse check nested.pulse\n", "env path and option arguments are recognized");
    expect_invalid("if pulse check nested.pulse; then echo ok; fi\n", "shell control statements are checked");
    expect_invalid("pulse>output\n", "command followed immediately by redirection is checked");
    expect_invalid("echo $(pulse check nested.pulse)\n", "command substitution is checked");
    expect_invalid("echo \"$(pulse check nested.pulse)\"\n", "quoted substitution is checked");
    expect_invalid("echo `pulse check nested.pulse`\n", "backtick substitution is checked");

    require(parse("echo pulse /tmp/pulse/file.pulse\n").ok(),
            "pulse in arguments and paths is not a recursive invocation");
    require(parse("echo 'pulse check nested.pulse'\n").ok(),
            "quoted literal is not a recursive invocation");
    require(parse("echo ok <<< pulse-host\n").ok(),
            "pulse in a target name is not a recursive invocation");
    require(parse("pulseaudio --version\n").ok(),
            "other executable names are not recursive invocations");
    require(parse("sudo -u pulse echo ok\n").ok(),
            "wrapper option arguments are not executable names");

    {
        const auto result = parse("echo ok ++  pulse check nested.pulse\n");
        require(!result.ok() && result.errors.front().location.column == 13,
                "recursive invocation diagnostic points to its command");
    }

    {
        std::string nested = "echo ";
        for (int i = 0; i < 130; ++i) nested += "$(echo ";
        for (int i = 0; i < 130; ++i) nested += ')';
        const auto result = parse(nested);
        require(!result.ok() && result.errors.front().message.find("nesting limit") != std::string::npos,
                "deeply nested command substitutions fail safely");
    }

    {
        const auto result = parse("echo 'unterminated\nvalid command\n");
        require(!result.ok(), "one bad line invalidates the complete file");
        require(result.plan.waves.empty(), "no partial plan survives a later error");
        require(result.errors.front().location.line == 1,
                "diagnostic retains the source line");
    }

    {
        pulse::plan::ExecutionPlan plan;
        pulse::plan::Wave wave;
        wave.location = {.line = 3, .column = 1};
        wave.sequences.push_back({{{"echo hello", {3, 1}}}});
        wave.targets = {"web1", "db1"};
        wave.has_explicit_targets = true;
        plan.waves.push_back(wave);

        const auto validation = pulse::plan::validate_structure(plan);
        require(validation.ok(), "well-formed plan passes structural validation");
    }

    {
        pulse::plan::ExecutionPlan plan;
        const auto validation = pulse::plan::validate_structure(plan);
        require(!validation.ok(), "empty plan fails structural validation");
        require(validation.issues.front().message.find("no executable waves") !=
                std::string::npos,
                "empty plan has a useful structural diagnostic");
    }

    {
        pulse::plan::ExecutionPlan plan;
        pulse::plan::Wave wave;
        wave.location = {.line = 4, .column = 1};
        wave.has_explicit_targets = true;
        wave.targets = {"web1", "web1"};
        wave.sequences.push_back({{{"   ", {.line = 4, .column = 5}},
                                   {"", {.line = 4, .column = 12}}}});
        wave.sequences.emplace_back();
        plan.waves.push_back(wave);

        const auto validation = pulse::plan::validate_structure(plan);
        require(!validation.ok(), "invalid AST invariants fail structural validation");
        require(validation.issues.size() >= 4,
                "validator reports empty command, empty sequence content and duplicate targets");
        bool found_whitespace_command = false;
        bool found_empty_command = false;
        for (const auto &issue: validation.issues) {
            if (issue.message.find("contains an empty command") == std::string::npos) continue;
            found_whitespace_command |= issue.location.line == 4 && issue.location.column == 5;
            found_empty_command |= issue.location.line == 4 && issue.location.column == 12;
        }
        require(found_whitespace_command, "whitespace command diagnostic points to its location");
        require(found_empty_command, "empty command diagnostic points to its location");
    }

    std::cout << "All parser and validator tests passed.\n";
    return EXIT_SUCCESS;
}
