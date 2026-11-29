{ Demonstra escopo lexicografico, frames, parametros por valor/VAR,
  procedimento global, procedimento aninhado e retorno de funcao.
  Resultado esperado apos montagem e execucao: 12. }
program mypas_demo(input, output);
var resultado: integer;

procedure incrementar_global;
begin
    resultado := resultado + 1
end;

procedure incrementar(var valor: integer);
begin
    valor := valor + 1
end;

procedure calcular(valor: integer; ajuste: real);
var local_inteiro: integer;
    local_real: real;

procedure subprograma_interno(var valor_referencia: integer);
begin
    local_inteiro := local_inteiro + valor_referencia;
    resultado := local_inteiro;
    incrementar(valor_referencia)
end;

begin
    local_inteiro := valor;
    local_real := ajuste;
    subprograma_interno(resultado);
    incrementar(resultado)
end;

function sucessor(valor: integer): integer;
begin
    sucessor := valor + 1
end;

begin
    resultado := 2;
    incrementar_global;
    calcular(5, 1.25);
    incrementar(resultado);
    resultado := sucessor(resultado)
end.
