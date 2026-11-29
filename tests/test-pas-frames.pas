{ * PONTO 9 regression: nested and sibling calls, value and VAR parameters, local storage, and function return.
  Expected process exit status after assembly and linking: 12. }
program frame_test(input, output);
var a: integer;
procedure increment_global;
begin
    a := a + 1
end;
procedure bump(var z: integer);
begin
    z := z + 1
end;
procedure outer(v: integer; f: real);
var x: integer;
    y: real;
procedure inner(var z: integer);
begin
    x := x + z;
    a := x;
    bump(z)
end;
begin
    x := v;
    y := f;
    inner(a);
    bump(a)
end;
function successor(n: integer): integer;
begin
    successor := n + 1
end;
begin
    a := 2;
    increment_global;
    outer(5, 1.25);
    bump(a);
    a := successor(a)
end.
