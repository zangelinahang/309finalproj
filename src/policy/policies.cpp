#include "policy/policies.h"

#include <utility>

AllowlistPolicy::AllowlistPolicy(const std::vector<std::string>& programs) {
    for (const std::string& program_name : programs) {
        programs_.insert(program_name);
    }
}

Decision AllowlistPolicy::evaluate(const CommandRequest& req) {
    if (programs_.find(req.program) != programs_.end()) {
        return Decision::allow("program is on allowlist", name());
    }

    return Decision::deny("program is not on allowlist", name());
}

ArgumentPatternPolicy::ArgumentPatternPolicy(std::vector<std::string> patterns)
    : patterns_(std::move(patterns)) {}

Decision ArgumentPatternPolicy::evaluate(const CommandRequest& req) {
    const std::string full_command = req.command_line();

    for (const std::string& pattern : patterns_) {
        if (!pattern.empty() && full_command.find(pattern) != std::string::npos) {
            return Decision::deny(
                "command contains forbidden pattern \"" + pattern + "\"",
                name());
        }
    }

    return Decision::allow("no forbidden pattern found", name());
}

ConfirmPolicy::ConfirmPolicy(const std::vector<std::string>& programs) {
    for (const std::string& program_name : programs) {
        programs_.insert(program_name);
    }
}

Decision ConfirmPolicy::evaluate(const CommandRequest& req) {
    if (programs_.find(req.program) != programs_.end()) {
        return Decision::ask("program requires confirmation", name());
    }

    return Decision::allow("program does not require confirmation", name());
}

RateLimitPolicy::RateLimitPolicy(std::size_t max_commands, double window_seconds, const Clock& clock)
    : max_(max_commands), window_(window_seconds), clock_(clock) {}

Decision RateLimitPolicy::evaluate(const CommandRequest&) {
    const double current_time = clock_.now_seconds();

    while (!times_.empty() && current_time - times_.front() >= window_) {
        times_.pop();
    }

    if (max_ == 0 || times_.size() >= max_) {
        return Decision::deny("rate limit exceeded", name());
    }

    times_.push(current_time);
    return Decision::allow("within rate limit", name());
}

std::size_t RateLimitPolicy::tracked() const noexcept { return times_.size(); }
