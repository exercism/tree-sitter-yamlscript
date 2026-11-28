/**
 * @file Tree-sitter grammar for YAMLScript, used by Exercism's representer
 * @author Exercism
 * @license MIT
 */

/// <reference types="tree-sitter-cli/dsl" />
// @ts-check

// YAMLScript code is YAML: a file is a block mapping whose keys and values
// are YAMLScript expressions. The external scanner (src/scanner.c) tracks the
// YAML indentation and decides which lines are mapping keys, so the grammar
// below only has to describe the expressions.

const IDENTIFIER =
  /([a-zA-Z_][a-zA-Z0-9_\-]*(::[a-zA-Z_][a-zA-Z0-9_\-]*)*(\/[a-zA-Z_][a-zA-Z0-9_\-]*)?[?!+*]*|%\d*)/;

// YAMLScript has no operator precedence. Operators are written with spaces
// around them, and a mix of operators needs parentheses.
const BINARY_OPERATORS = [
  '+', '-', '*', '/', '%', '**',
  '==', '!=', '<', '>', '<=', '>=',
  '&&', '||', '&&&', '|||',
  '=~', '!~',
  '..', '...',
  '->', '->>',
];

// `x =: 1` assigns, and `x +=: 1` updates.
const ASSIGNMENT_OPERATORS = ['=', '+=', '-=', '*=', '/=', '.=', '||=', '&&=', '|||=', '**='];

const POSTFIX_OPERATORS = ['.#', '.?', '.!', '.++', '.--', '.@'];

const PREC = {
  binary: 1,
  leading_member: 9,
  postfix: 10,
};

// A key ends with ":" or "::". After "::" the value switches between code
// and data: in data, a plain scalar such as `north` is a string.
function entryValue($, name, afterColon, afterDoubleColon) {
  return choice(
    seq(alias($._colon, ':'), optional(field(name, $[afterColon]))),
    seq(alias($._double_colon, '::'), optional(field(name, $[afterDoubleColon]))),
  );
}

module.exports = grammar({
  name: 'yamlscript',

  externals: $ => [
    $._newline,
    $._indent,
    $._dedent,
    $._key_start,
    $._compact_start,
    $._colon,
    $._double_colon,
    $._chain_colon,
    $._seq_dash,
    $.block_scalar,
    $._splat_star,
    $._error_sentinel,
  ],

  extras: $ => [/[ \t\r\n,]/, $.comment],

  supertypes: $ => [$._expression, $._form],

  rules: {
    source_file: $ => choice(
      seq($.tag, optional(seq($._newline, $._body))),
      optional($._body),
    ),

    _body: $ => choice($.block_mapping, $.block_sequence),

    _block_body: $ => choice($.block_mapping, $.block_sequence, $._expressions),

    block: $ => seq($._indent, $._block_body, $._dedent),

    block_mapping: $ => seq($._entry, repeat(seq($._newline, $._entry))),

    _compact_mapping: $ => seq(
      $._compact_start,
      $._entry,
      repeat(seq($._newline, $._entry)),
      $._dedent,
    ),

    _entry: $ => choice(
      $.pair,
      $.assignment,
      $.function_definition,
      $.anonymous_function_definition,
      $.explicit_pair,
    ),

    block_sequence: $ => seq($.sequence_item, repeat(seq($._newline, $.sequence_item))),

    sequence_item: $ => seq(alias($._seq_dash, '-'), optional($._node)),

    pair: $ => seq(
      $._key_start,
      field('key', $.key),
      entryValue($, 'value', '_value', '_data_value'),
    ),

    key: $ => choice(
      $._expressions,
      seq(optional($._expressions), alias($.partial_binary_expression, $.binary_expression)),
      '=>',
    ),

    // `a +: b` means `a + b`: the key ends with the operator.
    partial_binary_expression: $ => prec.left(PREC.binary, seq(
      field('left', $._expression),
      field('operator', alias(choice(...BINARY_OPERATORS), $.operator)),
    )),

    assignment: $ => seq(
      $._key_start,
      field('left', $._expressions),
      field('operator', alias(choice(...ASSIGNMENT_OPERATORS), $.operator)),
      entryValue($, 'right', '_value', '_data_value'),
    ),

    function_definition: $ => seq(
      $._key_start,
      field('keyword', choice('defn', 'defn-', 'defmacro')),
      field('name', $.identifier),
      optional(field('parameters', $.parameters)),
      entryValue($, 'body', '_value', '_data_value'),
    ),

    anonymous_function_definition: $ => seq(
      $._key_start,
      'fn',
      field('parameters', choice($.parameters, alias($.vector, $.parameters))),
      entryValue($, 'body', '_value', '_data_value'),
    ),

    explicit_pair: $ => seq(
      '?',
      field('key', alias($._expressions, $.key)),
      $._newline,
      entryValue($, 'value', '_node', '_data_node'),
    ),

    // A mapping value.
    _value: $ => choice(
      seq($._properties, optional(choice($._expressions, $.block))),
      $._expressions,
      $.block,
      $.block_scalar,
    ),

    // A sequence item or an explicit pair's value, which can also be a
    // mapping that starts on the same line.
    _node: $ => choice(
      $._value,
      alias($._compact_mapping, $.block_mapping),
      seq($._properties, alias($._compact_mapping, $.block_mapping)),
      seq($._compact_start, $.block_sequence, $._dedent),
    ),

    _properties: $ => choice($.tag, alias('+', $.tag)),

    // Data mode, after "::" or "=::".
    _data_value: $ => choice(
      seq($._properties, optional(choice($._data_scalars, $._data_block))),
      $._data_scalars,
      $._data_block,
      $.block_scalar,
    ),

    _data_node: $ => choice(
      $._data_value,
      alias($._data_compact_mapping, $.block_mapping),
      seq($._properties, alias($._data_compact_mapping, $.block_mapping)),
      seq($._compact_start, alias($.data_sequence, $.block_sequence), $._dedent),
    ),

    _data_block: $ => alias($.data_block, $.block),

    data_block: $ => seq(
      $._indent,
      choice(
        alias($.data_mapping, $.block_mapping),
        alias($.data_sequence, $.block_sequence),
        $._data_scalars,
      ),
      $._dedent,
    ),

    data_mapping: $ => seq($._data_entry, repeat(seq($._newline, $._data_entry))),

    _data_compact_mapping: $ => seq(
      $._compact_start,
      $._data_entry,
      repeat(seq($._newline, $._data_entry)),
      $._dedent,
    ),

    _data_entry: $ => choice(
      alias($.data_pair, $.pair),
      alias($.data_explicit_pair, $.explicit_pair),
    ),

    data_pair: $ => seq(
      $._key_start,
      field('key', alias($._data_scalars, $.key)),
      entryValue($, 'value', '_data_value', '_value'),
    ),

    data_explicit_pair: $ => seq(
      '?',
      field('key', alias($._data_scalars, $.key)),
      $._newline,
      entryValue($, 'value', '_data_node', '_node'),
    ),

    data_sequence: $ => seq(
      alias($.data_sequence_item, $.sequence_item),
      repeat(seq($._newline, alias($.data_sequence_item, $.sequence_item))),
    ),

    data_sequence_item: $ => seq(alias($._seq_dash, '-'), optional($._data_node)),

    _data_scalars: $ => repeat1(choice(
      $.plain_scalar,
      $.number,
      $.string,
      $.boolean,
      $.nil,
      $.vector,
      $.map,
    )),

    plain_scalar: _ => token(prec(0, seq(
      /[^\s\-?:,\[\]{}#&*!|>'"%@`]/,
      repeat(choice(/[^:#\n]/, /:[^ \t\r\n:]/, /[^ \t\r\n]#/)),
    ))),

    tag: _ => /![^\s]*/,

    _expressions: $ => repeat1($._expression),

    _expression: $ => choice($.binary_expression, $._form),

    binary_expression: $ => prec.left(PREC.binary, seq(
      field('left', $._expression),
      field('operator', alias(choice(...BINARY_OPERATORS), $.operator)),
      field('right', $._expression),
    )),

    _form: $ => choice(
      $.identifier,
      $.keyword,
      $.number,
      $.string,
      $.character,
      $.regex,
      $.boolean,
      $.nil,
      $.call,
      $.member_expression,
      alias($.leading_member_expression, $.member_expression),
      $.postfix_expression,
      $.chain_call,
      $.parenthesized_expression,
      $.anonymous_function,
      $.vector,
      $.map,
      $.set,
      $.splat,
      $.quote,
    ),

    // `\'reverse` is the symbol itself, unevaluated.
    quote: $ => seq('\\\'', $._form),

    call: $ => prec(PREC.postfix, seq(
      field('function', $._form),
      field('arguments', $.arguments),
    )),

    arguments: $ => seq(
      token.immediate('('),
      choice(alias('*', $.splat), repeat($._expression)),
      ')',
    ),

    parameters: $ => seq(
      token.immediate('('),
      choice(alias('*', $.splat), repeat($._expression)),
      ')',
    ),

    member_expression: $ => prec(PREC.postfix, seq(
      field('object', $._form),
      '.',
      field('property', $._property),
    )),

    // A chain that continues the key's value, as in `nums: .map(verse)`.
    leading_member_expression: $ => prec(PREC.leading_member, seq(
      '.',
      field('property', $._property),
    )),

    _property: $ => choice($.identifier, $.number, $.string, $.variable),

    variable: $ => seq('$', alias(token.immediate(IDENTIFIER), $.identifier)),

    postfix_expression: $ => prec(PREC.postfix, seq(
      field('operand', $._form),
      field('operator', alias(choice(...POSTFIX_OPERATORS), $.operator)),
    )),

    // `x:f` calls f on x.
    chain_call: $ => prec(PREC.postfix, seq(
      field('object', $._form),
      alias($._chain_colon, ':'),
      field('function', $.identifier),
    )),

    // Parentheses hold either an infix expression, a call written as a list
    // (`(map f xs)`), or a call to an operator (`(+ a b)`).
    parenthesized_expression: $ => seq(
      '(',
      choice(
        seq(field('operator', alias(choice(...BINARY_OPERATORS), $.operator)), repeat($._expression)),
        repeat($._expression),
      ),
      ')',
    ),

    anonymous_function: $ => seq('\\(', repeat($._expression), ')'),

    vector: $ => seq(choice('[', '-[', '+['), repeat($._expression), ']'),

    map: $ => seq(choice('{', '-{', '+{'), repeat($._expression), '}'),

    set: $ => seq('\\{', repeat($._expression), '}'),

    splat: $ => seq(alias($._splat_star, '*'), $.identifier),

    identifier: _ => IDENTIFIER,

    keyword: _ => /:[a-zA-Z_][a-zA-Z0-9_\-]*[?!]?/,

    number: _ => /-?\d+(\.\d+)?([eE][-+]?\d+)?/,

    string: _ => token(seq(
      optional(/[-+]/),
      choice(
        seq('"', repeat(choice(/[^"\\]/, /\\(.|\n)/)), '"'),
        seq('\'', repeat(choice(/[^']/, '\'\'')), '\''),
      ),
    )),

    character: _ => /\\\\([a-zA-Z]\w*|\S)/,

    regex: _ => token(seq('/', choice(/[^\s\/\\]/, /\\./), repeat(choice(/[^\/\\]/, /\\./)), '/')),

    boolean: _ => choice('true', 'false'),

    nil: _ => 'nil',

    comment: _ => token(seq('#', /.*/)),
  },
});
