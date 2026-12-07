; SPDX-License-Identifier: MIT
; Minimal C++ highlight query for Loom.
; Broad captures come first; specific ones later so they win when applied in order.

(comment) @comment

(string_literal) @string
(char_literal) @string
(raw_string_literal) @string
(system_lib_string) @string

(number_literal) @number

(primitive_type) @type.builtin
(type_identifier) @type
(namespace_identifier) @namespace
(field_identifier) @property

(identifier) @variable

(function_declarator declarator: (identifier) @function)
(call_expression function: (identifier) @function)
(call_expression function: (field_expression field: (field_identifier) @function))

(preproc_include) @preproc
(preproc_def) @preproc
(preproc_function_def) @preproc
(preproc_ifdef) @preproc

[
    "if"
    "else"
    "for"
    "while"
    "do"
    "switch"
    "case"
    "default"
    "break"
    "continue"
    "return"
    "goto"
    "try"
    "catch"
    "throw"
    "new"
    "delete"
    "class"
    "struct"
    "union"
    "enum"
    "namespace"
    "using"
    "typedef"
    "template"
    "typename"
    "public"
    "private"
    "protected"
    "virtual"
    "static"
    "const"
    "constexpr"
    "inline"
    "extern"
    "mutable"
    "volatile"
    "explicit"
    "friend"
    "operator"
    "sizeof"
    "alignof"
] @keyword
