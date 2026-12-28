# Annium Language Syntax Reference

A working reference to `.ann` source syntax, built incrementally from reading `src/annium/annium.l` / `annium.y` and real registered signatures — **not a complete spec**. Extend this file as new syntax is investigated; don't let it silently go stale (if you find a section wrong while working on the grammar, fix it in the same change). Referenced from `CLAUDE.md`.

## Builtin type keywords

From `builtin_qnid` (`src/annium/builtin_ids.hpp`) and `builtin_types` (`src/annium/annium_environment.cpp`):

| Keyword | Meaning |
|---|---|
| `i8`, `u8`, `i16`, `u16`, `i32`, `u32`, `i64`, `u64` | fixed-width integers (note: **`u8`/`u16`/...**, not `ui8`/`ui16`/... — that spelling is only used VM-internally for `blob_type`, see `sonia::invocation::blob_type` in `modules/sonia-prime`) |
| `f16`, `f32`, `f64` | fixed-width floats |
| `integer` | arbitrary-precision integer (bigint) |
| `decimal` | arbitrary-precision decimal |
| `bool` | boolean |
| `string` | string |
| `object` | opaque host/extern object handle |
| `callable` | first-class callable value |
| `any` | untyped/dynamic |
| `typename` | the type of types — see "typename-mode parameters" below |
| `tuple`, `array`, `function`, `functor`, `union` | compound/structural type constructors |

## Integer literals

Decimal (`255`) or hexadecimal: `0x` or `0X` and at least one hex digit of either case (`0xFF`, `0Xff`). Both are the same `integer` constant of any size, so a hexadecimal literal fits wherever a decimal one does. The sign is the unary minus (`-0x80`). `e` is a digit there, not an exponent: `0x1e+5` is `0x1e + 5`. A hexadecimal literal has no fraction. Tests: `tests/test-suite/hex_literals.ann`.

## Decimal literals

A literal with a point or an exponent (`100.0`, `24000.`, `1e-300`) is a `decimal` constant, exact whatever its digits and exponent.

- As an `f16`, `f32` or `f64` (a variable, an argument, a default) it is the nearest value of that type: `let r: f64 = 0.1;`. A value beyond the type's range (`1e400` as `f64`) is a compile error; one too small for it (`1e-400`) is 0.
- As an integer type it has to be that integer: `let n: i32 = 1000.0;` compiles; `1.5` and, for `u8`, `1000.0` are errors.
- Beside a run-time value it is a `decimal`, whatever its value: for `x: f64` both `x + 0.5` and `x + 0.05` are `decimal`, and so is `x + d` with `let d = 0.05`. A `decimal` isn't cast to a floating type implicitly. For floating arithmetic give the literal its type: `x + 0.05 as f64`, or `let d = 0.05 as f64`.
- `/` of two literals is exact or a compile error (`100.0 / 250.0` is `0.4`, `1.0 / 3.0` doesn't compile). `/` and `%` have no run-time form for `decimal`, so there a literal beside a floating value takes the type of the value (`x / 0.1` is an `f64`); beside an integer it is a compile error (`n / 0.5`; write `n / 0.5 as f64`).

Tests: `tests/test-suite/decimal_literals.ann`, `numeric_types.ann`.

## String literals

`"..."` or `'...'`. A `string` holds UTF-8 bytes; the source text between the quotes is taken as is (UTF-8), except for the escape sequences `\"`, `\'`, `\\`, `\/`, `\b`, `\f`, `\n`, `\r`, `\t` and `\uXXXX` — a UTF-16 code unit in four hex digits, written as a surrogate pair (`"😀"`) for a code point above U+FFFF, stored as its UTF-8 bytes. Any other `\` sequence is a lexical error (`annium.l`, `<STR>`/`<STR2>`; the value is built by `normilize_json_string`, sonia-prime's `parsers/utility.hpp`). Tests: `tests/test-suite/string_literals.ann`.

String functions (`substring`, `find`, `trim_*`, ...) count in bytes, not code points: `substring(self: s, $start, $length)` takes `$length` bytes from byte `$start` (all the rest by default; a negative `$length` drops that many bytes from the end; an empty string when `$start` is past the end), and `find` gives the byte offset of the first occurrence, or -1.

Bytes ↔ string: `s.encode($encoding = "utf-8", on_error: encoding_error = .strict) -> [u8]` and `b.decode($encoding = "utf-8", on_error: encoding_error = .replace) -> string`; the encoding is a name (`"utf-16le"`, `"windows-1251"`, ...): UTF-8/16LE/16BE/32LE/32BE always, any ICU encoding where the runtime is built with ICU (`AnniumWithIcu` / `ANNIUM_WITH_ICU`). `.replace` gives U+FFFD for an ill-formed input sequence and `?` for a character the target encoding lacks. Tests: `tests/test-suite/encoding.ann`, `encoding_icu.ann` (`"requires": ["icu"]` in `annium_suite.json`: skipped by a build without ICU).

JSON: `json::escape(s)` (the inside of a JSON string literal) and `json::quote(s)` (the literal with its quotes), always available, constant-folded for a constant argument. `json::parse(text) -> object` gives a native node of an array or object document; `json::get(node, key)` reads a member by a key (a string for an object's member, an integer for an array's element) as a `json::value` — `enum json::value { Null, Bool(value: bool), Number(value: decimal), String(value: string), Array(node: object), Object(node: object) }`, narrowed with `match` (`String(value $s) => $s`); Null is a JSON null and a missing member alike. Plus `json::has(node, key)`, `json::size(node)`, `json::keys(node)` (sorted: the parser keeps an object's members sorted by name), `json::type(node)` and `json::stringify(node)`. The other way: `json::from(x) -> json::value` of a bool, a number (as decimal), a string, an array, a struct (an Object by its named fields; positional fields aren't supported) or a `json::value`, and `json::stringify(x)` of a `json::value`, a struct or an array — compact JSON, members sorted by name. Tests: `tests/test-suite/json.ann`.

## Function/parameter declaration

A parameter is written as (informally, several grammar productions in `annium.y:780-861` cover the combinations):

```
[name | $internalName] [: [runtime|constexpr] constraint] [default]
```

- **Modifier** (`runtime` / `constexpr`, before the type): `runtime T` requires an actual runtime value; `constexpr T` requires a compile-time constant; omitted = `constexpr_or_runtime_type` (either is accepted, and the matcher decides per call site).
- **Unnamed positional**: just a constraint, no name — `runtime`, `runtime integer`, `constexpr string`, or a bare type name like `integer` (defaults to `constexpr_or_runtime_type`). Example: `"__to_integer(runtime)->integer"`.
- **Named, caller-visible**: `name: constraint` — e.g. `"decimal(text: string)->decimal|()"`.
- **Named, internal-only** (not part of the call-site signature, just a label used in the result-type expression or for readability): `$name: constraint`, where `$name` lexes as `CONTEXT_IDENTIFIER` (`$` followed by **letters**, `annium.l:104`). Example: `"__array_set_at($arr: runtime, $index: runtime integer, $value)"`.
- **Named, caller-visible name + separate internal name**: `name $internalName: constraint` — see "External name + internal name" below.
- **Placeholder**: `_` matches any single positional argument without binding a name.
- **Variadic**: trailing `...` — `"__print(runtime ..., runtime integer)"`.
- **Optional**: `name?: constraint` with a default-value spec.

### `$0` / `$1` / `$$` are NOT parameter names

`$0`, `$1`, ... lex as `RESERVED_IDENTIFIER` (`$` followed by a plain number, `annium.l:105`) — a **completely different token** from `$name` (`CONTEXT_IDENTIFIER`). `RESERVED_IDENTIFIER` is only valid in **expression position**, inside a function body or a result-type expression, meaning "the value of the Nth positional argument" — e.g. `assert_equal`'s body uses `$0 == $1`; `"__array_tail(~runtime tuple(_, $t...))->tuple($t...)"`'s result type references a *pattern-bound* `$t`, not this reserved form. You cannot declare a parameter named `$0` — the grammar's `internal-identifier` production only accepts `CONTEXT_IDENTIFIER`. Use a letters-based `$name` instead.

### Call-site argument matching: named vs. positional

Whether a parameter's declared name starts with `$` decides how its argument must be written at the call site — this is independent of the `runtime`/`constexpr` modifier and of whether the parameter has a default:

- **Declared with an external (non-`$`) name** (`name: constraint` or `name $internalName: constraint`) — the argument **must** be passed by that name: `f(name: value)`. Named arguments may appear in **any order**.
- **Declared as `$name` only** (no external name) — the parameter is **positional only**; nothing is written at the call site for it. Positional arguments are matched strictly in **declaration order**, regardless of where any named arguments are interleaved among them at the call site.

This is why `bootstrap.ann`'s `starts_with(self: ~ runtime string, $prefix: runtime string) -> bool` must be called as `starts_with(self: "hello", "he")`, not `starts_with("hello", "he")`: `self` has an external name (no `$`), so it's mandatory and named; `$prefix` has none, so it's positional and unnamed at the call site. The same applies to `substring(self: ~ runtime string, $start: runtime u32, $length: runtime i32 = i32.max)`: `substring(self: "hello", 1, 3)`.

### External name + internal name: `name $internalName: constraint`

A parameter can declare *both* a caller-facing external name and a separate implementation-facing internal name, e.g. `f(count $n: integer)`: the call site writes `count:`, the body refers to the value as `$n` (like Swift's external/internal parameter name pairs). This is `named_parameter_name` (`ast_terms.hpp`) with both `external_name` and `internal_name` set. Plain `name: constraint` is the same struct with `internal_name` left empty (the body then refers to the parameter by its external name directly); plain `$name: constraint` is the other variant, `unnamed_parameter_name` (no external name — positional, per above).

## Struct field declaration

`struct Name => (fields)` / `struct Name(params) => (fields)` (`annium.y`'s `field:` production). Each field is one of:

- **Named, runtime-typed**: `name: type-expr [= default]` — e.g. `x: i32`, `radius: f64 = 1.0`.
- **Named, constexpr-valued**: `name => expr` — a compile-time-computed field, not a caller-supplied one.
- **Positional (unnamed)**: just a `type-expr` (optionally with a default), no name — e.g. the second field in `Point => (x: i32, i32)`. Struct construction still accepts it, matched positionally (`Point(1, 2)`), because a struct is backed by an underlying tuple (`tuple_of`) and tuples have always supported unnamed elements — `struct_entity`/`struct_init_pattern` already branch on the field having a name or not. There is no `x.property`-style named accessor for a positional field (nothing to key it on); read it back positionally off the underlying tuple, or via a structural pattern (`~PointLike($x, $y)`).

## Enums

`enum Name { case-decl, ... };` (`annium.y`'s `case-decl`). Every `enum` — even an old-style, all-bare one — is `union(Name::Case1, Name::Case2, ...)`; there's no separate integer-backed enum representation any more (see `IMPLEMENTATION_NOTES.md`'s "Retiring `enum_entity`" section). Each case is one of:

- **Bare**: just an identifier, e.g. `Empty`. Contributes the constexpr identifier atom `.Empty` (the same value `.Empty` written on its own would evaluate to) as a `union` member. If *every* case in the enum is bare, this lands on the union machinery's own "all-const" fast path — a bare integer tag at runtime, no `[value,tag]` array — the same layout the old dedicated enum representation always used.
- **Structural**: `Name(fields)` — same field syntax as a struct (named, constexpr, or positional; see "Struct field declaration" above) — e.g. `Leaf(name: string, value: integer)`. Declares a real nested struct type, `EnumName::CaseName`, reachable and usable exactly like any other `struct`, and contributes that struct type as a `union` member. A structural case's fields can be *all* constexpr-valued (`OK(text => "OK", value => 200)`) — still a structural case at the grammar/union level (a nested struct member, not the bare-case atom fast path below), but since every field is baked in rather than caller-supplied, `init()` takes no arguments and produces a genuine constexpr value of that case's own struct type (`tests/test-suite/enums/enum_constexpr_cases.ann`; see `IMPLEMENTATION_NOTES.md`'s "All-constexpr structural enum cases" section for the mechanism).

The three kinds (bare, all-constexpr structural, runtime-field structural) mix freely in one `enum` — `tests/test-suite/enums/mixed_enum.ann` exercises all three together, including `match`. A concrete case value (a `EnumName::Case` struct instance, or a bare case's `.CaseName` atom) implicitly casts into the `EnumName` union the same way any value casts into a `union(...)` it's a member of. `to_integer(enumVal)` works generically for any union this way, not just an enum-declared one, returning the active case's ordinal. `to_string(enumVal)` is plain `.ann`-level sugar (`bootstrap.ann`) that unwraps the union and delegates to the active value's own `to_string` — for a bare case that's just `to_string(identifier)` (the case's own name), but for a structural case it's whatever that case's struct type produces (the generic runtime-object printer, absent a dedicated `to_string` for it) — there's no case-name lookup for `to_string` the way there is for `to_integer`'s ordinal; see `IMPLEMENTATION_NOTES.md`'s "`to_string` of a union" section.

A **bare** case can also be reached by dotted access on the enum type itself — `EnumName.CaseName` — which directly produces a `EnumName`-typed value (equivalent to `let x: EnumName = .CaseName;`, just in one step). A **structural** case has the same shorthand with arguments — `EnumName.CaseName(args)` — which constructs `EnumName::CaseName(args)` (the plain struct) and immediately casts the result into `EnumName`, in one step (equivalent to `let x: EnumName = EnumName::CaseName(args);`). This is `a.b(args)` member-call sugar (see "Member calls" above), not `member_expression`/`get` like the bare-case, no-args form — it's backed by a generic `::invoke(self: typename union(...), ...)` overload (`bootstrap.ann`) plus `typeof`'s reflection-only union overload (`entities/union/union_typeof_pattern.cpp`), see `RESOLVED.md`'s `EnumName.CaseName(args)` entry. Consume a `EnumName`-typed value with `match` (below).

## `match`

```
match scrutinee {
    Pattern1 => expr1,
    Pattern2 { statements... },
    _ => expr3
}
```

Narrows a `union`-typed (or structural-enum-typed) `scrutinee` down to its active case. Each arm is `[$name COLON] pattern function-body`, i.e. an ordinary structural `pattern` (`Leaf`, `{.Empty}`, `_`, etc. — the same pattern language `~Case(...)`-shaped parameter constraints already use), optionally preceded by a `$name:` binding, followed by either `=> expr` or a `{ ... }` block, exactly like a function body. Arms are comma-separated, including block-bodied ones. Inside an arm, the matched value itself is reachable via `$0` by default (the arm compiles to a one-parameter, unnamed/positional function, same as any other unnamed parameter — `$0`/`$1`/... reference positional arguments, see "Function/parameter declaration" above), e.g. `Leaf => $0.name` — or, if the arm is written with a leading `$name:` (the same `internal-identifier COLON pattern-mod` shape an ordinary function parameter uses), via that `$name` instead: `$leaf: Leaf => $leaf.name`. Either way it's positional-only (no external, non-`$` name is possible here — `apply`'s own dispatch always calls each arm's synthesized overload positionally).

A structural case's arm pattern can be written with its enum-local short name (`Leaf`) instead of the fully-qualified one (`Tree::Leaf`) — `match` resolves the scrutinee's union type once and, for any bare single-segment pattern name that matches one of the union's case names, rewrites it to the qualified name before matching (fully-qualified names still work too, unaffected). A bare case (a constexpr atom, no struct — `Empty`) can be written the same short way; under the hood it's rewritten to a *value* pattern (the same shape `{.Empty}` produces, which also still works directly), since a bare case has no type of its own to match nominally.

A structural case's arm can also destructure its named fields directly: `Leaf(name $n, value $v) => $n` binds `$n`/`$v` to the case's own `name`/`value` fields — their actual runtime values, not just their types. This is `match`-specific sugar, not general structural pattern matching against a struct's fields: the arm is rewritten under the hood into a bare type check plus `let $n = $0.name;`/`let $v = $0.value;` prepended to the body (see `IMPLEMENTATION_NOTES.md`'s "Field-destructuring match arms" section). Only named fields with a plain `$name` bind (or no bind at all, a no-op) are supported; positional fields, `...`, and any additional constraint on a field are rejected. Outside `match`, `~Tree::Leaf(name $n)` as an ordinary parameter/pattern constraint does **not** work — a struct's own signature describes its constructor/type-selector shape (empty for a plain struct), not its instance fields, so there's nothing there to destructure against.

`match` desugars to the existing `apply(to: scrutinee, visitor: ...)` union-dispatch builtin — see `IMPLEMENTATION_NOTES.md`'s "`match` expression" section — so it inherits `apply`'s behavior wholesale: runtime dispatch via a native switch on the union's tag, per-arm result-type unification (same type if all arms agree, `union(...)` of the distinct types otherwise — the same algorithm a function's own multiple `return`s use), casting into an already-known expected type when the `match` itself feeds a `return`/`let`, and exhaustiveness as an emergent compile error (a union member with no covering arm fails to resolve against the synthesized visitor, the same as calling a function with no matching overload).

## Member calls (`a.b(args)`) desugar to ordinary functional lookup

`a.b(args)` is sugar, resolved in two steps, tried in order:

1. `b(self: <type of a>, args)` — a plain call to a functional named `b` whose `self` parameter matches `a`'s type.
2. If no such pattern matches: `invoke(self: <type of a>, method: __identifier, args)` — the generic dynamic-dispatch fallback (used for e.g. host/extern objects with no compile-time-known member set).

So member-call syntax needs no special declaration on the callee's side: any function with a `self`-named first parameter (e.g. `starts_with(self: ~ runtime string, ...)`) is callable both as `starts_with(self: x, ...)` and as `x.starts_with(...)` — they're the same call, just written differently.

## `@concept` constraints

`@name` attached to a parameter pattern requires a registered compile-time predicate `fn name(t: typename) -> bool`; the parameter matches only if calling that predicate with the candidate's type returns `true`. Multiple `@a @b` on one pattern is AND (all must pass). See `IMPLEMENTATION_NOTES.md` for how this is actually evaluated (`pattern_matcher::do_match_concepts`) and known predicates (`is_struct`, `tuple_of`, `numeric`).

A concept can be attached to a fully unnamed positional parameter, combined with an explicit `runtime`/`constexpr` modifier: `runtime @numeric` (`"__to_i8(runtime @numeric)->i8"`) — like any other unnamed positional parameter, it isn't referenced by name at the call site; use `$0`/`$1`/... in the body or result-type expression if you need to refer back to it. This form is a dedicated `parameter-decl` grammar alternative (`constraint-expression-specified-mod[mod] concept-expression-list[cpts]`, `annium.y`, next to the plain `constraint-expression-specified` abbreviated case) — don't confuse it with the *named* forms (`name: runtime @concept` / `$name: runtime @concept`, `annium.y:820,834`), which exist separately for when you actually need to bind and reference the parameter (e.g. from the result-type expression, à la `array_tail`'s `$t`).

A concept can also be attached to a parameter with *no* modifier and *no* name at all — just `@numeric`, or `@a @b`, standing alone as the whole parameter — e.g. `bootstrap.ann`'s `less(@numeric, @numeric)` / `less_eq`/`greater`/`greater_eq`. This is its own `parameter-decl` grammar alternative (`concept-expression-list[cpts] parameter-default-value-opt[default]`, `annium.y`, right next to the `UNDERSCORE concept-expression-list-opt[cpts] ...` case it mirrors) — like the other unnamed forms, it's positional (`$0`/`$1`/...). The modifier defaults to `constexpr_or_runtime_type`, same as the named placeholder case below, which is *why* a single such declaration (not a `runtime`/`constexpr` overload pair) is enough to both stay constexpr-foldable when called with constexpr arguments and still work at runtime otherwise — see `less_eq` for exactly that: unlike `less` itself (which has separate `runtime @numeric` / `constexpr @numeric` overloads so its two bodies can differ — a real runtime `__less` call vs. a `consteval __less` fold), `less_eq`/`greater`/`greater_eq` only need one bare-`@numeric` declaration each because their single body works unmodified in both contexts.

A named placeholder can default to the same modifier too — `self: @is_struct` (as in `bootstrap.ann`) — but that's a *different* `parameter-decl` alternative (`internal-identifier[intid] concept-expression-list-opt[cpts] ...`), the one that has a name (`self`) and an optional trailing concept list, not the fully bare one above.

A `@concept` can also sit on a *field inside a pattern application*, not just directly on the parameter itself — e.g. `self: ~ ref(of @is_struct)` (bare concept as a field's value, `pattern-field-sfx: concept-expression-list-opt`) or `ref(of $T @is_struct)` (a bound variable plus a trailing concept on the same field). This nests arbitrarily deep and is checked against that field's own real, unwrapped type (`pattern_matcher::do_match` recurses per field) — see `IMPLEMENTATION_NOTES.md`'s `@concept` section and `tests/test-suite/nested_concepts.ann`.

## `typename`-mode parameters

A parameter can require its argument to itself be a type (a `typename`-typed value, e.g. `SomeStruct` passed directly rather than an instance of it), via the bare `TYPENAME` pattern-mod grammar alternative (`annium.y`, `pattern-mod`). `is_struct`'s and `numeric`'s own single parameter both work this way. In C++ pattern implementations, this shows up as: the argument's `get_result_type(...)` equals `env.get(builtin_eid::typename_)`, and the type being tested is the argument's *value* (`arg_er.value()`), not its type. There used to be a `TILDA TYPENAME` alternative too (`self: ~ typename T`) producing the exact same AST as bare `TYPENAME` — pure duplication, not even a behavioral difference like `consteval` below — so it was removed; `self: typename T` (as in `bootstrap.ann`'s `::get` overloads) is now the only spelling. The `~` still matters for the other `pattern-mod` alternatives (`~`, `~ constexpr`, `~ runtime`) — there it disambiguates a structural pattern match from a plain nominal-type `constraint-expression`, so it can't be dropped from those.

## Casts

`value as Type` — an implicit cast to a written type (`binary_operator_type::CAST`). Example (`tests/test-suite/casts.ann`): `v0 as i32`, chainable: `v0 as i32 as i64`. It takes the nearest operand: `x + 0.05 as f64` is `x + (0.05 as f64)`, `a == b as i64` is `a == (b as i64)`; only unary operators bind tighter (`-1 as i8` is `(-1) as i8`). A `|` or `->` after the type continues the type: `v as i32 | string`.

An implicit cast (by `as`, or to the declared type of a variable, a parameter or a result) never loses precision at run time: `i32` to `i64`, `f64` or `decimal`, `f64` to `decimal`, but not back. A constant is checked by its value. `numeric_cast` is the explicit cast that can lose.

## Postfix `...` (ellipsis expansion)

`expr...` is a unary *postfix* operator (`compound-expression: syntax-expression[expr] ELLIPSIS`, `annium.y:1340-1343`; dispatches to the builtin `operator...(type: typename)`, implemented by `ellipsis_pattern` in `src/annium/entities/ellipsis/`). Its purpose is the same as C++'s pack expansion `pack...`: turn an identifier/tuple-of-identifiers pack into the values (or call arguments) it names. The mechanism differs, though — this isn't a template-style textual rewrite of a surrounding pattern; it's an ordinary operator that evaluates one constexpr operand (which must resolve to a `__qname`/identifier metaobject, or a signatured entity whose fields do) and pushes the corresponding value(s). Being a real operator over one operand rather than a textual pattern is exactly why it binds like one: **`ELLIPSIS` has the highest operator precedence in the grammar** (`annium.y:226`, above unary `-`/`!`/deref and every binary operator, just below the true postfix/primary tier — calls, member access, indexing), so `...` always grabs only the expression immediately to its left, not the widest enclosing expression the way C++'s pack expansion would.

In practice this matches how it's actually written in `bootstrap.ann`'s `min`/`max`/`foldl`/`foldr`: `head($rest)...`, `tail($rest)...`, `$elements...` — the operand is always already atomic (an identifier or a call result), so tight binding is invisible. It only matters for a *computed* operand: `a + b...` means `a + (b...)`, not `(a + b)...`; to expand the result of a compound expression, parenthesize it explicitly — `(a + b)...` — since `grouped-expression` closes on `CLOSE_PARENTHESIS` before `...` is even seen, so it always applies to the parenthesized group as a whole regardless of `ELLIPSIS`'s precedence.

## `&&` and `||`

`a && b` is `b` if `a` is true, else `false`; `a || b` is `a` if `a` is true, else `b`. `a` is evaluated exactly once, `b` only when it is the result. `a` may be of any type that converts to `bool` implicitly, as the condition of an `if`. `&` and `|` on bools always evaluate both sides.

- **The result is a value, not only a bool**: `cond && "x" || "y"` is a string. Its type covers all values the operator can yield: `bool && bool` is a `bool`; for operands of different types it is a flat `union` (`flag && name` is `union(false, string)`), from which `||` removes what is known to be false (`flag && name || "none"` is a `string`).
- **A constant left operand selects the result at compile time.** The operand it makes unreachable isn't analyzed at all, like the dead branch of an `if` with a constant condition: `false && unknown_name` compiles. Behind a runtime left operand every error is reported.
- `__and(a, b)` and `__or(a, b)` are the same functions called directly. A script may overload them for its own types; the arguments of such an overload are evaluated before the call, as of any function.

## Bitwise operators and shifts

`a & b`, `a | b`, `a ^ b`, `a << n`, `a >> n` work on the integers (`i8`..`u64`, `integer`); floats and `decimal` are rejected. `&`, `|` and `^` also take two `bool`s and give a `bool`. (`|` of types makes a union, `&` of tuple types concatenates them.) There are no compound forms (`&=`, `<<=`, ...).

- **`&`, `|`, `^`** join the types of the operands as `+` does; a literal adapts to the type of the other operand. A negative `integer` behaves as its two's complement without end, the same as the fixed-width types: `-1 & 255 == 255`.
- **`<<`, `>>`** have the type of `a`; the type of `n` doesn't matter. A bare literal is an `integer`, so `1 << n` is an `integer` too.
  - `<<` drops the bits that don't fit into a fixed-width type and loses nothing on `integer`.
  - `>>` rounds down: `-5 >> 1 == -3`. It is arithmetic for the signed types and `integer`, logical for the unsigned ones.
  - An `n` of the width of `a` or more is fine: `<<` gives 0, `>>` gives 0, or -1 for a negative `a`.
  - A negative `n` is an error, and so is `integer << n` with `n` over 1048576 (2^20), which would allocate a lot of memory for an `n` out of a broken file. Both are reported at compile time if `n` is a constant, otherwise at run time.
- **Precedence**, from loose to tight: `||`, `&&`, `|`, `^`, `&`, comparisons, `..`, shifts, `+ -`, `* / %`. As in C, `a & 3 == 1` is `a & (3 == 1)`; but `..` is looser than the shifts.

## `extern fn`

```
extern fn name(runtime T1, runtime T2, ...) [-> R];
```

Declares a natively-implemented function with no body. All parameters must be `runtime` (rejected otherwise — see `IMPLEMENTATION_NOTES.md`). The runtime lookup name is the qname joined with `::` (e.g. `namespace foo { extern fn bar(...); }` → looked up as `"foo::bar"`).

## `let` with explicit type

`let name: Type = expr;` — e.g. `let fltvar: f16 = 100;`, `let s8: i8 = -5;`. Useful for constructing a value of a specific fixed-width type from an untyped (bigint/decimal-default) literal in tests.

## Double-underscore builtins are ordinary callables

Names like `__to_integer`, `__print`, `__get_frame_stack_height`, `__to_i8` are not special syntax — they're just registered functionals with a conventional `__`-prefixed name (signalling "compiler/library-internal"), callable exactly like any other function from `.ann` source: `__to_i8(x)`, `assert_equal(__get_frame_stack_height(), 1)`.

## `consteval` / `consteval(condition)`

`consteval expr` forces `expr` through compile-time evaluation (CTFE) even when it would otherwise be a runtime call — see `CONSTEVAL_CTFE_PLAN.md` / `IMPLEMENTATION_NOTES.md`'s `consteval` section. `expr` is a `syntax-expression` (`annium.y:1104`), so it binds like a unary prefix operator (same precedence as unary `-`).

`consteval(condition) expr` — guarded form, analogous to C++'s `explicit(bool)`/`noexcept(bool)` (`annium.y`, next to the plain rule). `condition` must itself resolve to a compile-time `bool`; `true` behaves exactly like plain `consteval expr` above, `false` skips forcing and `expr` gets its ordinary constexpr-or-runtime interpretation. Lets one definition serve both a `runtime` and a `constexpr` parameter: `inline fn sqrt(@numeric) -> f64 => consteval(is_const($0)) __sqrt(runtime_cast($0));`, instead of `bootstrap.ann`'s current separate `runtime @numeric` / `constexpr @numeric` overload pair for `sqrt`/`log`/`floor`/`ceil`/`pow`/`round`.

### `name: consteval value` — parameter pattern matching one specific compile-time value

A named parameter can require the caller's argument to equal one specific compile-time value (not just any value of some type), via `name: consteval expr` in a `parameter-decl` (`pattern-mod`'s `CONSTEVAL syntax-expression` alternative, `annium.y`, next to the `TILDA`-prefixed pattern-mod alternatives). This is how `bootstrap.ann`'s `::get` overloads dispatch on the property being looked up — `::get(self: typename f32, property: consteval .pi) -> f32 => ...` only matches a call whose `property` argument is exactly the identifier `.pi`, so `f32.pi`/`f32.min`/`f32.max`/etc each resolve to their own overload. The matcher (`parameter_matcher.cpp`) additionally rejects a `typename` argument here with a dedicated error, distinguishing it from a plain type/pattern constraint.

Unlike the other `pattern-mod` modifiers (`~ constexpr`, `~ runtime`, `~ typename`, bare `~`), `consteval` here takes **no** leading `~` — `COLON CONSTEVAL ...` doesn't collide with any other `parameter-decl`/`constraint-expression` alternative, so the tilde would be pure noise (the same reasoning that already gives bare `typename` its own tilde-less alternative, `annium.y:1003-1004`, alongside `~ typename`). There used to be a second, shorter-looking way to write this — `name => value` — but it duplicated this exact mechanism through a different code path (a plain `constexpr_value` equality check instead of the full pattern matcher, so it silently skipped the typename rejection above) and saw exactly one real use in the whole codebase; it was removed in favor of `consteval` being the single spelling.

## Iterators for `make_array(from_iterator:)`, and `filter`

`make_array(from_iterator: it)` (`entities/array/array_from_iterator_make_pattern.cpp`) builds an array of unknown size from any value `it` for which `has_next(it)` and `next(it)` resolve: it calls `has_next` until it is false and `next` after each true. The element type is `next`'s result type; the result is `[T]` (no size), also when no element is produced. An iterator is an ordinary struct plus those two overloads, taking it as `~T` in an `inline fn`. A field assigned there (`$0.index = ...`) is seen by the next call — in `has_next` as well as in `next` — only because the struct's fields live in a shared buffer: `$0` is a copy of the caller's value, not the caller's variable (`IMPLEMENTATION_NOTES.md`, "Copying vs. sharing a value"). So, until the language has an explicit reference for this (`FUTURE_WORK.md`, "Value vs. reference semantics"):

- **Give the iterator an `integer` index and the array it walks** (or another iterator), as below. A struct whose runtime fields fit in 14 bytes — a lone `index`, two `i32`s — is copied instead of shared, its `index` never advances, and `make_array` loops forever.
- **`make_array(from_iterator: it)` uses up `it`**: it advances that variable too, and a second `make_array` over it gives an empty array. Build the iterator in the call (`new T(...)`, `make_filter_iterator(...)`), or a fresh one per use.
- **Don't rely on `let b = a` making a copy or an alias** of a struct or array you then modify: today it depends on the value's size. Modify a value through one name only. `has_next` may run a loop to skip elements (it is the place a filter moves to the next kept element), and should declare `-> bool`.

```
struct group_filter => (names: [string], index: integer = 0);

inline fn has_next(~group_filter) -> bool {
    while $0.index < size($0.names) {
        if keep($0.names, $0.index) { return true; }
        $0.index = $0.index + 1;
    }
    return false;
}

inline fn next(~group_filter) -> string {
    let i = $0.index;
    $0.index = i + 1;
    return $0.names[i];
}

fn shown($names: [string]) -> [string] => make_array(from_iterator: new group_filter(names: $names));
```

The iterator is built with `new T(fields...)` in an expression, or `let it: T = init(fields...);` (a field with a default may be left out). Two things to keep in mind when writing one:

- `a && b` and `a || b` evaluate `b` only when it is needed (see "`&&` and `||`"), so a bounds check may guard an index: `i < size(a) && a[i] == x`.
- A function called with a constant argument is specialized for it: with `fn keep($a: [string], $i: integer)`, `keep(a, 0)` makes `$i` the constant `0`, and `let j = $i + 1; ... j = j + 1;` fails (`j` is a constant, not an lvalue). Declare such a parameter `$i: runtime integer`.

`bootstrap.ann` has the filter over an array ready-made — `filter(array, predicate: f)` keeps the elements `f(x)` is true for, `filter(array, index_predicate: f)` the ones `f(array, index)` is true for (the predicate can look at the elements around the index):

```
let evens = filter(nums, predicate: fn($x: integer) -> bool => $x % 2 == 0);
let shown = filter(names, index_predicate: keep);                  // keep($names, $i: runtime integer) -> bool
let rest  = filter(names, predicate: fn[banned]($n: string) -> bool => $n != banned);
```

`f` is a function name or a lambda without captures (a compile-time `__qname`) or a capturing lambda (a runtime functor). The iterators behind them, `make_filter_iterator(from_array: a, predicate: f)` and `make_filter_iterator(from_array: a, index_predicate: f)`, combine with `make_transform_iterator` like any other. See `tests/test-suite/filter_iterator.ann`.
