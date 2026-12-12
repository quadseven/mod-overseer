// The audit observer seam is replayed through the Python harness, which
// applies the repository's core patch to the pinned ChatCommand.cpp fixture
// and compiles the real ChatCommandNode::TryExecuteCommand body - with the
// real walk and refusal bodies around it - against a model of the handler
// and command tree. tests/replay_audit_observer_seam.py says what each
// scenario proves. Run from the repository root.
#include <cstdlib>
#include <iostream>

int main()
{
    if (std::system("python3 -B tests/replay_audit_observer_seam.py") == 0)
        return EXIT_SUCCESS;
    std::cerr << "audit observer seam replay failed\n";
    return EXIT_FAILURE;
}
