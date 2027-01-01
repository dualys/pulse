#include "pulse/config/config.hpp"
#include "pulse/plan/parser.hpp"
#include "pulse/target/resolver.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {
    void require(const bool condition, const char *message) {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\\n';
            std::exit(EXIT_FAILURE);
        }
    }
}

int main() {
    const auto config = pulse::config::parse(
        "# Pulse target configuration\\n"
        "[group production]\\n"
        "targets = web1, web2\\n"
        "[group database]\\n"
        "targets = db1\\n");
    require(config.ok(), "valid target configuration parses");

    const auto plan = pulse::plan::parse(
        "uptime\\n"
        "systemctl status nginx <<< web1, web2\\n"
        "systemctl restart nginx <<< @production\\n"
        "pg_isready <<< @database, db2\\n");
    require(plan.ok(), "valid plan parses");

    const auto resolved = pulse::target::resolve(plan.plan, config.config);
    require(resolved.ok(), "valid targets resolve");
    require(resolved.waves.size() == 4, "every wave is resolved");
    require(resolved.waves[0].targets.size() == 1 &&
            resolved.waves[0].targets[0].kind == pulse::target::TargetKind::Local,
            "implicit target resolves to local");
    require(resolved.waves[1].targets.size() == 2 &&
            resolved.waves[1].targets[0].name == "web1",
            "direct SSH destinations are preserved");
    require(resolved.waves[2].targets.size() == 2 &&
            resolved.waves[2].targets[1].name == "web2",
            "groups expand in declaration order");
    require(resolved.waves[3].targets.size() == 2 &&
            resolved.waves[3].targets[0].name == "db1",
            "group and direct targets can be combined");

    const auto unknown = pulse::plan::parse("uptime <<< @missing\\n");
    require(unknown.ok(), "unknown group remains a semantic resolution error");
    require(!pulse::target::resolve(unknown.plan, config.config).ok(),
            "unknown group is rejected");

    const auto duplicate = pulse::plan::parse("uptime <<< @production, web1\\n");
    require(duplicate.ok(), "duplicate after expansion is checked by resolver");
    require(!pulse::target::resolve(duplicate.plan, config.config).ok(),
            "duplicate expanded destination is rejected");

    const auto bad_config = pulse::config::parse(
        "[group production]\\n"
        "targets = web1, web1\\n");
    require(!bad_config.ok(), "duplicate group members are rejected");

    const auto empty_config = pulse::config::parse(
        "[group empty]\\n"
        "targets = \\n");
    require(!empty_config.ok(), "empty groups are rejected");

    std::cout << "All target resolver tests passed.\\n";
    return EXIT_SUCCESS;
}
