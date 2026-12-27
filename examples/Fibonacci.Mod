MODULE Fibonacci;

IMPORT Out;

CONST
   N = 20;

VAR
   i : INTEGER;

PROCEDURE Fib* (n : INTEGER) : INTEGER; (* n >= 0 *)
BEGIN
   IF n < 2 THEN RETURN n END;
   RETURN Fib(n - 1) + Fib(n - 2)
END Fib;

BEGIN
   i := 0;
   WHILE i < N DO
      Out.Int(Fib(i), 0); Out.Ln;
      i := i + 1
   END
END Fibonacci.
