# Semantic analyzer

The semantic analyzer walks the syntax tree produced by the parser. It resolves identifiers, checks
types, and evaluates constant expressions.

## Deviations from specification

The analyzer differs from the language specification in the following ways:

* NIL

NIL is not supported in constant expressions, so a constant cannot be declared as NIL.

* DIV and MOD

DIV and MOD behave like / and % in C.
