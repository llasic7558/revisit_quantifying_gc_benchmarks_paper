#include "intersection_state.hpp"

namespace org { namespace sunflow { namespace core {

IntersectionState::IntersectionState()
    : u(0.0f), v(0.0f),
      instance(nullptr), id(0),
      current(nullptr),
      stack(), rstack() {
    // std::array value-initialization zero-fills POD members of StackNode and
    // every float in rstack. No heap allocations.
}

StackNode* IntersectionState::getStack() {
    return stack.data();
}

int IntersectionState::getStackTop() const {
    return current == nullptr ? 0 : 64;
}

float* IntersectionState::getRobustStack() {
    return rstack.data();
}

bool IntersectionState::hit() const {
    return instance != nullptr;
}

void IntersectionState::reset() {
    u = 0.0f;
    v = 0.0f;
    instance = nullptr;
    id = 0;
    current = nullptr;
}

void IntersectionState::setIntersection(int id_, float u_, float v_) {
    instance = current;
    id = id_;
    u = u_;
    v = v_;
}

IntersectionState& IntersectionState::thread_local_instance() {
    static thread_local IntersectionState instance;
    return instance;
}

}}}  // namespace org::sunflow::core
