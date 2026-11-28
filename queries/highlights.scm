(comment) @comment

(tag) @keyword.directive

[
  "defn"
  "defn-"
  "defmacro"
  "fn"
] @keyword.function

(function_definition
  name: (identifier) @function)

(call
  function: (identifier) @function.call)

(call
  function: (member_expression
    property: (identifier) @function.method.call))

(chain_call
  function: (identifier) @function.call)

(parameters
  (identifier) @variable.parameter)

(assignment
  left: (identifier) @variable)

(keyword) @string.special.symbol

(string) @string

(block_scalar) @string

(plain_scalar) @string

(regex) @string.regexp

(character) @character

(number) @number

(boolean) @boolean

(nil) @constant.builtin

(operator) @operator

[
  "=>"
  "?"
] @keyword

[
  ":"
  "::"
  "-"
  "."
] @punctuation.delimiter

[
  "("
  ")"
  "["
  "]"
  "-["
  "+["
  "{"
  "}"
  "-{"
  "+{"
  "\\("
  "\\{"
] @punctuation.bracket

(identifier) @variable
