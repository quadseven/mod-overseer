# The decisions layer compiles with no core type in it

The module's rules were private static members of the worldserver script inside the adapter translation unit, so nothing could include them and the only thing exercising them was a text check that their source contained no `->`. We moved every decision that needs nothing from the world into `overseer_decisions.{h,cpp}`, which include the C++ standard library and nothing else, and made the file list of the decisions check the test: if an AzerothCore type ever reaches them, the check stops compiling. The cost is real, a decision that does need a core type has to stay in the adapter or take its facts as arguments, and that is the intended friction.

## Considered Options

- Keep the predicates where they were and strengthen the text check: rejected, because a seam nothing can reach is a comment about a seam, and a text check cannot fail when a rule stops being reachable.
- Give the decisions their own build system: rejected, because the core already globs `modules/*/src`, so a second source file needs no build file of this module's own.
