(* Source: "Message handler" example, Wikipedia, CC BY-SA 4.0
   https://en.wikipedia.org/w/index.php?oldid=1383487675 (Oberon)
   Changed: messages carry fields; added names, state and the figure list. *)
MODULE Figures; (* Abstract module *)

CONST
   visible* = 0; marked* = 1; (* elements of the state of a figure *)
   initial = {visible};

TYPE
   Name*   = ARRAY 32 OF CHAR;
   Figure* = POINTER TO FigureDesc;

   Message*  = RECORD handled* : BOOLEAN END;
   DrawMsg*  = RECORD (Message) pen* : CHAR END;
   ClearMsg* = RECORD (Message) blank* : CHAR END;
   MarkMsg*  = RECORD (Message) on* : BOOLEAN END;
   MoveMsg*  = RECORD (Message) dx*, dy* : INTEGER END;

   Handler* = PROCEDURE (f : Figure; VAR msg : Message);

   FigureDesc* = RECORD (* Abstract *)
      name*  : Name;
      state* : SET;
      handle : Handler;
      next   : Figure
   END;

VAR
   first  : Figure; (* list of all figures *)
   count* : INTEGER;

PROCEDURE Handle* (f : Figure; VAR msg : Message);
BEGIN
   IF f.handle # NIL THEN f.handle(f, msg) END
END Handle;

PROCEDURE Init* (f : Figure; name : Name; handle : Handler);
BEGIN
   f.name := name;
   f.state := initial;
   f.handle := handle;
   f.next := first;
   first := f;
   count := count + 1
END Init;

PROCEDURE Broadcast* (VAR msg : Message);
   VAR f : Figure;
BEGIN
   f := first;
   WHILE (f # NIL) & ~msg.handled DO
      Handle(f, msg);
      f := f.next
   END
END Broadcast;

PROCEDURE Find* (name : ARRAY OF CHAR) : Figure;
   VAR f : Figure;
BEGIN
   f := first;
   LOOP
      IF f = NIL THEN EXIT END;
      IF f.name = name THEN EXIT END;
      f := f.next
   END;
   RETURN f
END Find;

BEGIN
   first := NIL;
   count := 0
END Figures.
