# tree-sitter-yamlscript

This is a [tree-sitter](https://tree-sitter.github.io/) grammar for [YAMLScript](https://yamlscript.org/) (YS), the language taught on [Exercism's YAMLScript track](https://exercism.org/tracks/yamlscript).
Exercism's representer uses it to parse students' solutions.

The grammar covers YAMLScript v0, the version used by files that start with `!YS-v0` or `!yamlscript/v0`.

## How it works

A YAMLScript file is a YAML document, so the grammar has two layers:

- The external scanner in `src/scanner.c` handles the YAML layer.
  It tracks indentation, decides which lines are mapping keys (a line with `: ` outside quotes and brackets), and reads block scalars.
- `grammar.js` describes the YAMLScript expressions inside keys and values: calls, `.` and `:` chains, infix operators, operator-first parentheses such as `(+ a b)`, literals and collections.

After `::` (or `=::`), a value is in data mode, and plain text such as `north` parses as a `plain_scalar`.
Another `::` inside data switches back to code.

The tree has these nodes for the representer:

- `function_definition` (`defn name(params): body`), `anonymous_function_definition` (`fn(params): body`) and `anonymous_function` (`\(...)`)
- `parameters`, `assignment` (`x =: value`), `pair`, `explicit_pair` and `key`
- `call`, `member_expression`, `chain_call`, `binary_expression`, `postfix_expression` and `parenthesized_expression`
- `identifier`, `keyword`, `number`, `string`, `character`, `regex`, `boolean`, `nil`, `plain_scalar` and `block_scalar`
- `block`, `block_mapping`, `block_sequence` and `comment`

## What it doesn't parse yet

- YAML flow mappings with `: ` inside braces, such as `{a: 1}`.
- YAML anchors, aliases and document markers (`---`, `...`).
- Only `::` switches between code and data mode. Tags such as `!code`, `!data` and a bare `!` parse as tags and leave the mode as it is.
- String interpolation (`"$name"`) is part of the `string` token, so names inside strings are not separate nodes.

## Building and testing

```sh
npx tree-sitter-cli@0.25.10 generate
npx tree-sitter-cli@0.25.10 test
```

The tests in `test/corpus/` use code from the track's example solutions and hand-written snippets.
