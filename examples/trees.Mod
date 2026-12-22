MODULE Trees;

CONST
  N = 32;

TYPE
  Tree* = POINTER TO Node;
  Node = RECORD
    name: ARRAY N OF CHAR;
    left, right: Tree
  END;

VAR
  t: Tree;

PROCEDURE InsertTree* (VAR t: Tree; name: ARRAY OF CHAR);
    VAR p, q: Tree;
BEGIN
    IF t = NIL THEN
      NEW(t);
      t.name := name;
      t.left := NIL; t.right := NIL
    ELSE
      p := t;
      q := NIL; (* father *)
      WHILE p # NIL DO
        q := p;
        IF name < p.name THEN
          p := p.left
        ELSIF name > p.name THEN
          p := p.right
        ELSE
          RETURN
        END
      END;
      (* creat new node *)
      NEW(p);
      p.name := name;
      p.left := NIL; p.right := NIL;
      (* insert node *)
      IF name < q.name THEN
        q.left := p
      ELSE
        q.right := p
      END
    END
END InsertTree;

PROCEDURE SearchTree* (t: Tree; name: ARRAY OF CHAR): Tree;
  VAR p: Tree;
BEGIN
  p := t;
  WHILE (p # NIL) & (name # p.name) DO
    IF name < p.name THEN
      p := p.left
    ELSE
      p := p.right
    END
  END;
  RETURN p
END SearchTree;

BEGIN
  t := NIL;
  InsertTree(t, "Bob");
  InsertTree(t, "Alice")
END Trees.
