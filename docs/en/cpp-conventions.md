# C++ conventions

Use the [architecture guidance](architecture.md#keep-c-dependencies-local) to choose
subsystem boundaries before applying these conventions.

Use C++23, `snake_case`, and trailing return types. Prefer `const auto` for immutable locals,
`auto` for locals whose type is clear, and `///` for documentation comments. Use anonymous
namespaces for file-local declarations, and avoid standard namespace imports at global scope.
Wrap user-facing strings for translation. Run the [repository formatter](../../build-scripts/README.md#format-and-lint)
rather than aligning code by hand.

- Use references for required borrowed objects, `std::optional` for a possibly absent value,
  and `std::expected` for a result that may fail. Prefer a named result struct to a pair or
  tuple with positional meaning.
- Prefer a free function if it does not need private state. Forward-declare types in headers
  where a complete definition is not needed. Prefer a small separate header when touching a
  heavily included header would introduce unnecessary dependencies.
- Use designated initializers and an options struct for functions with more than three
  parameters. Keep a plain loop when index access, mutation, or early exits make it clearer.
  Otherwise prefer `std::ranges`, `std::views`, or a suitable existing helper.
  Keep `std::views` imports function-local.
- Put new C++ files in subdirectories covered by the formatter. Follow the
  [analysis script notes](../../scripts/README.md#c-analysis) when moving older code.

## PIMPL for private subsystem state

When adding functionality to a heavily included class, check for an existing subsystem that
can own the behavior and state. Extend its existing implementation when it fits. Consider
`pimpl<T>` for private state whose implementation types would otherwise introduce frequently
changing dependencies into the class header.

Forward-declare `T` in the owning header. Define the owner's destructor and any constructors,
copy and move operations, or member functions that need the complete type out of line, where
`T` is defined. `Character` uses this pattern for encumbrance data and defines its destructor
in the implementation file. [Character declaration](../../src/character.h) · [Character implementation](../../src/character.cpp)

Check construction and copy costs before adding a member. The repository's `pimpl<T>`
always allocates a `T`, including during copy and move construction. Consider how often the
owner is constructed or accessed and preserve its copy, move, and save behavior. Use direct
storage when the allocation or indirection costs outweigh the dependency benefit. [PIMPL wrapper](../../src/pimpl.h)

## Implementing ranges

Choose the concept that the implementation actually supports. A forward iterator needs a valid
default state, copy assignment, equality, and postfix increment returning the previous value.
A reference member prevents default copy assignment. Before storing a pointer to the range,
check whether iterators must outlive it.

The [map iterator](../../src/map_iterator.h) keeps its bounds rather than retaining a pointer to
the view. Check the concept with `static_assert` and exercise iteration separately: concept
success does not prove that increment visits the right elements.
