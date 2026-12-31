# Semantic analyzer

The semantic analyzer walks the syntax tree produced by the parser. It resolves identifiers, checks
types, and evaluates constant expressions.

## Deviations from specification

The analyzer differs from the language specification in the following ways:

* NIL

NIL is not supported in constant expressions, so a constant cannot be declared as NIL.

* DIV and MOD

DIV and MOD behave like / and % in C.

* PROCEDURE*

The asterisk in PROCEDURE* is an optional hint in the specification. It is accepted but not used. 
This implementation considers every procedure declared at module scope to be assignable to variables
and usable as a parameter to other functions.

* Strings

Strings with one character (e.g., "a") are always a character constant, never a string. They cannot be
assigned to, compared with or copied to an array of characters. Use an array of characters with size 1
to denote such a string.

* Recursive types

The specification does not explicitly say whether a type can refer to itself in its own declaration.
This implementation only allows it through a pointer.
