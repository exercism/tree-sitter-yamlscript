; Scopes

(function_definition) @local.scope

(anonymous_function_definition) @local.scope

(anonymous_function) @local.scope

; Definitions

(function_definition
  name: (identifier) @local.definition.function)

(parameters
  (identifier) @local.definition.parameter)

(parameters
  (vector
    (identifier) @local.definition.parameter))

(parameters
  (splat
    (identifier) @local.definition.parameter))

(assignment
  left: (identifier) @local.definition.var)

(assignment
  left: (vector
    (identifier) @local.definition.var))

(assignment
  left: (splat
    (identifier) @local.definition.var))

; References

(identifier) @local.reference
