(* Source: "Message handler" example, Wikipedia, CC BY-SA 4.0
   https://en.wikipedia.org/w/index.php?oldid=1383487675 (Oberon)
   Changed: import alias, New takes position, size; added canvas, Square, Key. *)
MODULE Rectangles;

IMPORT F := Figures;

CONST
   width = 40; height = width DIV 2;
   space = 20X;

TYPE
   Rectangle* = POINTER TO RectangleDesc;
   RectangleDesc* = RECORD (F.FigureDesc)
      x, y, w, h : INTEGER
   END;
   Square* = POINTER TO SquareDesc;
   SquareDesc* = RECORD (RectangleDesc) side* : INTEGER END;

VAR
   canvas : ARRAY height, width OF CHAR;
   clear  : F.ClearMsg;

PROCEDURE^ Move* (r : Rectangle; dx, dy : INTEGER);

PROCEDURE Fill (r : Rectangle; ch : CHAR);
   VAR row : INTEGER;

   PROCEDURE Line (); (* nested: uses r, ch and row of Fill *)
      VAR col : INTEGER;
   BEGIN
      col := r.x;
      WHILE col < r.x + r.w DO canvas[row, col] := ch; col := col + 1 END
   END Line;

BEGIN
   row := r.y;
   IF (r.w <= 0) OR (r.h <= 0) THEN RETURN END;
   REPEAT Line(); row := row + 1 UNTIL row = r.y + r.h
END Fill;

PROCEDURE Mark* (r : Rectangle; on : BOOLEAN);
BEGIN
   IF on THEN r.state := r.state + {F.marked}
   ELSE r.state := r.state - {F.marked}
   END
END Mark;

PROCEDURE Area* (f : F.Figure) : INTEGER;
BEGIN
   IF f IS Square THEN
      WITH f : Square DO RETURN f.side * f.side END
   ELSIF f IS Rectangle THEN RETURN f(Rectangle).w * f(Rectangle).h
   ELSE RETURN 0
   END
END Area;

PROCEDURE Key* (r : Rectangle; ch : CHAR);
BEGIN
   CASE ch OF
     "h", "H" : Move(r, -1, 0)
   | "l", "L" : Move(r, 1, 0)
   | "0" .. "9" : Mark(r, ~(F.marked IN r.state))
   ELSE Fill(r, ch)
   END
END Key;

PROCEDURE Move* (r : Rectangle; dx, dy : INTEGER);
BEGIN
   r.x := (r.x + dx) MOD width; r.y := (r.y + dy) MOD height
END Move;

PROCEDURE* Handle* (f : F.Figure; VAR msg : F.Message);
   VAR r : Rectangle;
BEGIN
   r := f(Rectangle);
   IF    msg IS F.DrawMsg THEN Fill(r, msg(F.DrawMsg).pen)
   ELSIF msg IS F.ClearMsg THEN Fill(r, msg(F.ClearMsg).blank)
   ELSIF msg IS F.MarkMsg THEN Mark(r, msg(F.MarkMsg).on)
   ELSIF msg IS F.MoveMsg THEN Move(r, msg(F.MoveMsg).dx, msg(F.MoveMsg).dy)
   END
END Handle;

PROCEDURE New* (VAR r : Rectangle; x, y, w, h : INTEGER);
BEGIN
   NEW(r);
   r.x := x; r.y := y; r.w := w; r^.h := h;
   F.Init(r, "rectangle", Handle)
END New;

BEGIN
   clear.blank := space; clear.handled := FALSE;
   F.Broadcast(clear)
END Rectangles.
