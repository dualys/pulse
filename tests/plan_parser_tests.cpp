#include "pulse/plan/parser.hpp"
#include <cstdlib>
#include <iostream>

static void require(bool ok, const char* message) {
    if (!ok) { std::cerr << "FAIL: " << message << '\n'; std::exit(EXIT_FAILURE); }
}
int main() {
    using pulse::plan::parse;
    auto r = parse(
        "# deploy\n"
        "apt update ++ apt upgrade -y <<< web1, web2\n"
        "uptime // free -h <<< @production\n"
        "git pull ++ make -j 8\n");
    require(r.ok(), "valid plan parses");
    require(r.plan.waves.size() == 3, "each non-empty line is a wave");
    require(r.plan.waves[0].sequences.size() == 1, "++ remains in one sequence");
    require(r.plan.waves[0].sequences[0].commands.size() == 2, "two sequential commands");
    require(r.plan.waves[0].targets.size() == 2, "two machine targets");
    require(r.plan.waves[1].sequences.size() == 2, "// creates parallel sequences");
    require(r.plan.waves[1].targets[0] == "@production", "group alias preserved");
    require(!r.plan.waves[2].has_explicit_targets, "no target clause means local");

    r = parse("# comment\n\n echo 'a ++ b' // printf \"x <<< y\" <<< host1\n~\nwhoami\n");
    require(r.ok(), "quoted operators and explicit separator parse");
    require(r.plan.waves.size() == 2, "comments, blanks and tilde add no empty wave");
    require(r.plan.waves[0].sequences.size() == 2, "quoted operators are not separators");

    r = parse("echo ok ++\n");
    require(!r.ok() && r.plan.waves.empty(), "trailing operator invalidates whole plan");
    r = parse("uptime <<< web1, , db1\n");
    require(!r.ok() && r.plan.waves.empty(), "empty target invalidates whole plan");
    r = parse("echo ~/src\n");
    require(r.ok(), "tilde inside a command remains shell text");
    r = parse("echo 'unterminated\n");
    require(!r.ok(), "unterminated quote is rejected");

    std::cout << "All parser tests passed.\n";
}
