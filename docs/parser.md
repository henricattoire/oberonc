# LL(1) parser

The parser included in this compiler is a typical top-down, predictive parser. It uses one-token
lookahead since the Oberon grammar is sufficiently simple that the parser can determine which 
non-terminal to parse next by inspecting only the next token.

## Deviations from grammar

The parser differs from the language specification in the following ways:

* PROCEDURE

Procedure declarations and types always have formal parameters; zero arguments are written as ().

* RECORD

Records need to have at least one field.

* CASE

Case branches cannot be empty.

* Statements

Statements cannot be empty.
