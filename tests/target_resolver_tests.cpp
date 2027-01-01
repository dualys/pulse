#include "pulse/config/config.hpp"
#include "pulse/plan/parser.hpp"
#include "pulse/target/resolver.hpp"

#include <array>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {
    void require(const bool condition, const char *message) {
        if (!condition) {
            std::cerr << "FAIL: " << message << '\n';
            std::exit(EXIT_FAILURE);
        }
    }
}

int main() {
    const auto config = pulse::config::parse(
        "# Pulse target configuration\n"
        "[group production]\n"
        "targets = web1, web2\n"
        "[group database]\n"
        "targets = db1\n");
    require(config.ok(), "valid target configuration parses");

    const auto plan = pulse::plan::parse(
        "uptime\n"
        "systemctl status nginx <<< web1, web2\n"
        "systemctl restart nginx <<< @production\n"
        "pg_isready <<< @database, db2\n");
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

    const auto ordered_groups_plan = pulse::plan::parse(
        "uptime <<< @production, @database\n");
    require(ordered_groups_plan.ok(), "multiple group references parse in one wave");
    const auto ordered_groups = pulse::target::resolve(ordered_groups_plan.plan, config.config);
    require(ordered_groups.ok(), "multiple groups resolve in one wave");
    require(ordered_groups.waves[0].targets.size() == 3 &&
            ordered_groups.waves[0].targets[0].name == "web1" &&
            ordered_groups.waves[0].targets[1].name == "web2" &&
            ordered_groups.waves[0].targets[2].name == "db1",
            "group expansion preserves declaration and member order");

    const auto qualified_plan = pulse::plan::parse(
        "uptime <<< deploy@web1, admin@[2001:db8::1]\n");
    require(qualified_plan.ok(), "user-qualified and IPv6 destinations parse");
    const auto qualified = pulse::target::resolve(qualified_plan.plan, config.config);
    require(qualified.ok() && qualified.waves[0].targets.size() == 2 &&
            qualified.waves[0].targets[0].name == "deploy@web1" &&
            qualified.waves[0].targets[1].name == "admin@[2001:db8::1]",
            "user-qualified and IPv6 destinations resolve without rewriting");

    pulse::plan::ExecutionPlan repeated_group_plan;
    pulse::plan::Wave repeated_group_wave;
    repeated_group_wave.has_explicit_targets = true;
    repeated_group_wave.targets = {"@production", "@production"};
    repeated_group_plan.waves.push_back(repeated_group_wave);
    require(!pulse::target::resolve(repeated_group_plan, config.config).ok(),
            "duplicate group references are rejected after expansion");

    pulse::config::Config manually_empty_group;
    manually_empty_group.groups.push_back({"empty", {}});
    const auto empty_group_plan = pulse::plan::parse("uptime <<< @empty\n");
    require(empty_group_plan.ok(), "empty group reference parses");
    require(!pulse::target::resolve(empty_group_plan.plan, manually_empty_group).ok(),
            "a group with no members cannot resolve a wave");

    const auto later_failure_plan = pulse::plan::parse(
        "uptime <<< web1\n"
        "uptime <<< @missing\n");
    require(later_failure_plan.ok(), "a later unknown group is a resolution error");
    const auto later_failure = pulse::target::resolve(later_failure_plan.plan, config.config);
    require(!later_failure.ok(), "failure in a later wave rejects resolution");
    require(later_failure.waves.empty(),
            "resolution failure returns no partial waves from earlier successes");

    const auto unknown = pulse::plan::parse("uptime <<< @missing\n");
    require(unknown.ok(), "unknown group remains a semantic resolution error");
    require(!pulse::target::resolve(unknown.plan, config.config).ok(),
            "unknown group is rejected");

    const auto duplicate = pulse::plan::parse("uptime <<< @production, web1\n");
    require(duplicate.ok(), "duplicate after expansion is checked by resolver");
    require(!pulse::target::resolve(duplicate.plan, config.config).ok(),
            "duplicate expanded destination is rejected");

    const auto bad_config = pulse::config::parse(
        "[group production]\n"
        "targets = web1, web1\n");
    require(!bad_config.ok(), "duplicate group members are rejected");

    const auto empty_config = pulse::config::parse(
        "[group empty]\n"
        "targets = \n");
    require(!empty_config.ok(), "empty groups are rejected");

    const auto multiple_groups = pulse::config::parse(
        "[group first]\n"
        "targets = host1\n"
        "[group second]\n"
        "targets = host2\n");
    require(multiple_groups.ok(), "group storage remains valid after vector growth");
    require(multiple_groups.config.groups.size() == 2 &&
            multiple_groups.config.groups[1].targets[0] == "host2",
            "the second group retains its own target list");

    const auto repeated_empty_key = pulse::config::parse(
        "[group empty]\n"
        "targets = \n"
        "targets = host1\n");
    require(!repeated_empty_key.ok(), "an empty targets value still counts as a defined key");

    const auto malformed_user = pulse::config::parse(
        "[group production]\n"
        "targets = @host1\n");
    require(!malformed_user.ok(), "empty username prefix is rejected");

    const auto empty_user = pulse::config::parse(
        "[group production]\n"
        "targets = user@\n");
    require(!empty_user.ok(), "empty host suffix is rejected");

    const auto ascii_name = pulse::config::parse(
        "[group prod-é]\n"
        "targets = host1\n");
    require(!ascii_name.ok(), "non-ASCII group names are rejected consistently");

    const auto ipv6_target = pulse::config::parse(
        "[group ipv6]\n"
        "targets = [2001:db8::1]\n");
    require(ipv6_target.ok(), "bracketed IPv6 destinations are accepted");

    const auto ssh_destinations = pulse::config::parse(
        "[group ssh]\n"
        "targets = deploy@web1, admin@[2001:db8::1]\n");
    require(ssh_destinations.ok(), "user-qualified host and IPv6 destinations are accepted");
    require(pulse::plan::parse("uptime <<< deploy@web1, admin@[2001:db8::1]\n").ok(),
            "plan parsing accepts the same SSH destination forms");

    const std::array invalid_members{
        "user@", "user@@host", "web/host", "[2001:db8::1", "web]", "[2001:db8::zz]"
    };
    for (const std::string_view member : invalid_members) {
        const auto invalid = pulse::config::parse(
            "[group existing]\n"
            "targets = host1\n"
            "[group production]\n"
            "targets = " + std::string(member) + "\n");
        require(!invalid.ok(), "malformed SSH group members are rejected");
        require(invalid.config.groups.empty(), "invalid configuration exposes no partial groups");
        require(!pulse::plan::parse("uptime <<< " + std::string(member) + "\n").ok(),
                "plan and config parsing reject the same malformed SSH destinations");
    }

    const std::string control_character_member = std::string("host") + '\x01' + "name";
    const auto control_character_config = pulse::config::parse(
        "[group production]\n"
        "targets = " + control_character_member + "\n");
    require(!control_character_config.ok(), "control characters in SSH destinations are rejected");
    require(control_character_config.config.groups.empty(),
            "control-character errors do not expose partial configuration");
    require(!pulse::plan::parse("uptime <<< " + control_character_member + "\n").ok(),
            "plan parsing rejects control characters in SSH destinations");

    const auto crlf_config = pulse::config::parse(
        "# CRLF input\r\n"
        "[group production]\r\n"
        "targets = deploy@web1, deploy@web2\r\n");
    require(crlf_config.ok(), "CRLF input and user-qualified destinations are accepted");
    require(crlf_config.config.groups[0].targets.size() == 2,
            "CRLF parser preserves all target entries");

    const auto duplicate_group = pulse::config::parse(
        "[group production]\n"
        "targets = web1\n"
        "[group production]\n"
        "targets = web2\n");
    require(!duplicate_group.ok(), "duplicate group declarations are rejected");

    const auto duplicate_key = pulse::config::parse(
        "[group production]\n"
        "targets = web1\n"
        "targets = web2\n");
    require(!duplicate_key.ok(), "duplicate targets keys are rejected");

    const auto key_outside_group = pulse::config::parse("targets = web1\n");
    require(!key_outside_group.ok(), "target entries outside a group are rejected");

    const auto malformed_section = pulse::config::parse(
        "[production]\n"
        "targets = web1\n");
    require(!malformed_section.ok(), "sections without the group prefix are rejected");

    const auto malformed_target = pulse::config::parse(
        "[group production]\n"
        "targets = web1,,web2\n");
    require(!malformed_target.ok(), "empty list elements are rejected");

    const auto malformed_username = pulse::config::parse(
        "[group production]\n"
        "targets = @web1\n");
    require(!malformed_username.ok(), "missing username before at-sign is rejected");

    const auto malformed_host = pulse::config::parse(
        "[group production]\n"
        "targets = deploy@\n");
    require(!malformed_host.ok(), "missing host after at-sign is rejected");

    const auto malformed_multiple_at = pulse::config::parse(
        "[group production]\n"
        "targets = deploy@@web1\n");
    require(!malformed_multiple_at.ok(), "multiple at-signs in a destination are rejected");

    const auto empty_group_location = pulse::config::parse(
        "# heading\n"
        "[group empty]\n");
    require(!empty_group_location.ok(), "group without targets is rejected");
    require(empty_group_location.issues[0].line == 2,
            "empty group diagnostic points to its declaration line");

    std::cout << "All target resolver tests passed.\n";
    return EXIT_SUCCESS;
}
