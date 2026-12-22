# oberonc

Compiler for the Oberon language[^1], written in C. The Dragon Book[^2] was used as a guide to implement the compiler.

## why oberon?

I chose Oberon because it is easy to learn, simple yet complete, and very efficient. These qualities make it an ideal
source language since the primary goal of this project is to explore compiler design principles, techniques, and tools.

## [docs](./docs/)

The repository contains the Oberon-2 language specification and other documentation needed to understand the code (e.g., the finite
state machines used by the lexer).

## disclaimer

Despite being unit tested, the compiler will contain bugs and produce unexpected results.

## todo

```bash
grep -RiEn "TOD(O)+:" src | sed -E 's/^(.*(TOD(O)+:).*)$/\2\1/' | sort -t':' -r -k1 | sed -E 's/^TOD(O)+://'
```

[^1]: [Oberon Language Report (1992)](https://www.mathematik.uni-ulm.de/oberon/reports/report-1992.html)
[^2]: [Compilers: Principles, Techniques, and Tools](https://en.wikipedia.org/wiki/Compilers:_Principles,_Techniques,_and_Tools)


