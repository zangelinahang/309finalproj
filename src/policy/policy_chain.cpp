#include "policy/policy_chain.h"

#include <utility>

bool PolicyChain::add(std::unique_ptr<Policy> child) {
    if (!child) {
        return false;
    }

    children_.push_back(std::move(child));
    return true;
}

std::size_t PolicyChain::size() const noexcept { return children_.size(); }

Decision PolicyChain::evaluate(const CommandRequest& req) {
    if (children_.empty()) {
        return Decision::deny("empty policy chain denies by default", name());
    }

    bool found_confirmation_request = false;
    Decision first_confirmation_request;

    for (const auto& child : children_) {
        Decision child_decision = child->evaluate(req);

        if (child_decision.kind == Decision::Kind::Deny) {
            return child_decision;
        }

        if (child_decision.kind == Decision::Kind::Ask &&
            !found_confirmation_request) {
            first_confirmation_request = child_decision;
            found_confirmation_request = true;
        }
    }

    if (found_confirmation_request) {
        return first_confirmation_request;
    }

    return Decision::allow("all policies allowed the command", name());
}
