# C++ conventions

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

## Implementing ranges

Choose the concept that the implementation actually supports. A forward iterator needs a valid
default state, copy assignment, equality, and postfix increment returning the previous value.
A reference member prevents default copy assignment. Before storing a pointer to the range,
check whether iterators must outlive it.

The [map iterator](../../src/map_iterator.h) keeps its bounds rather than retaining a pointer to
the view. Check the concept with `static_assert` and exercise iteration separately: concept
success does not prove that increment visits the right elements.
