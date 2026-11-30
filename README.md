# MyPas

Compilador didático simplificado para Pascal. Converte um programa-fonte em código assembly x86-64.

## Integrantes

- Nikolas Ribeiro Klasa
- Enzo Picelli Stevanato
- Felipe Pereira de Souza

## Executar

Linux/x86-64 com GCC:

```bash
make
./bin/mypas tests/test-pas-demo.pas test-pas-demo.s
gcc test-pas-demo.s -o test-pas-demo
./test-pas-demo
echo $?   # Esperado: 12
```

`make` não recebe argumentos de execução do MyPas. Execute cada linha separadamente:

```text
make
./bin/mypas tests/test-pas-demo.pas test-pas-demo.s
```

Não use `make ./bin/mypas ...`; nesse formato, o `make` tenta interpretar `./bin/mypas`, o arquivo Pascal e o arquivo `.s` como alvos da compilação.

Uso geral:

```bash
./bin/mypas arquivo.pas [saida]
```

`saida` é opcional e usa `a.out` por padrão. A saída só é publicada após compilação sem erros.

### Limpar e recompilar

Na raiz do projeto:

```bash
make clean       # remove build/
make             # recompila os objetos e gera bin/mypas
```

Para remover também o executável:

```bash
make mostlyclean # remove build/ e bin/
```

## Estrutura

- `src/`: implementação em C;
- `include/`: cabeçalhos públicos;
- `build/`: arquivos objeto;
- `bin/`: executável `mypas`;
- `tests/`: programas Pascal positivos e negativos;
- `Makefile`: compilação dos componentes.

## Testes

### Programa demonstrativo

O arquivo `tests/test-pas-demo.pas` reúne os principais recursos implementados:

- escopo global e procedimentos aninhados;
- variável local inteira e real;
- parâmetro por valor e por referência (`var`);
- static link entre registros de ativação;
- procedimento irmão e função com retorno.

Entrada:

```bash
make
./bin/mypas tests/test-pas-demo.pas test-pas-demo.s
gcc test-pas-demo.s -o test-pas-demo
./test-pas-demo
echo $?          # resultado esperado: 12
```

A sequência interna começa em `2`, soma incrementos e chamadas aninhadas e termina em `12`. Portanto, o status do processo é a saída verificável da montagem e execução do assembly.

### Casos adicionais

| Caso | Comando | Resultado esperado |
|---|---|---|
| Caso demonstrativo | `./bin/mypas tests/test-pas-demo.pas demo.s && gcc demo.s -o demo && ./demo; echo $?` | Saída `0`; status exibido `12` |
| Identificador não declarado | `./bin/mypas tests/test-pas-invalido.pas invalid.s` | Falha na análise semântica e nenhum arquivo publicado |
| Teste anterior de frames | `./bin/mypas tests/test-pas-frames.pas frames.s && gcc frames.s -o frames && ./frames; echo $?` | Compila e executa; status `12` |

### Casos numerados

Os arquivos abaixo representam os resultados esperados da validação atual do compilador:

| Caso | Arquivo | Resultado esperado |
|---|---|---|
| 01 | `tests/01_correto_aritmetica.pas` | Compila com sucesso: precedência, parênteses, divisão inteira (`div`) e resto (`mod`) |
| 02 | `tests/02_correto_controle.pas` | Compila com sucesso: estruturas `while`, `repeat`, `if`/`else` e booleanos |
| 03 | `tests/03_correto_reais.pas` | Compila com sucesso: tipos `real`, `double` e operações com ponto flutuante |
| 04 | `tests/04_correto_subprogramas.pas` | Compila com sucesso: função, procedimento e parâmetro `var` |
| 05 | `tests/05_correto_escopos.pas` | Compila com sucesso: procedimentos aninhados, escopo local e escopo global |
| 06 | `tests/06_erro_comentario.pas` | Falha com erro de sintaxe por comentário `{ ... }` não fechado |
| 07 | `tests/07_erro_sintaxe_recuperacao.pas` | Falha com erros sintáticos e semânticos recuperados pelo analisador |
| 08 | `tests/08_erro_tipos.pas` | Falha na análise semântica por atribuições e operações incompatíveis |
| 09 | `tests/09_erro_simbolos_nao_declarados.pas` | Falha na análise semântica por identificadores não declarados |
| 10 | `tests/10_erro_escopo_redeclaracao.pas` | Falha na análise semântica por redeclaração local e uso fora do escopo |

Para executar os dez casos numerados:

```bash
make
for f in tests/0{1..5}_*.pas tests/0{6..9}_*.pas tests/10_*.pas; do
    out="/tmp/$(basename "${f%.pas}").s"
    ./bin/mypas "$f" "$out"
done
```

Os casos `01`–`05` devem terminar com status `0` e gerar um arquivo assembly. Os casos `06`–`10` devem terminar com status `1` e não publicar o arquivo assembly solicitado.

## Implementação

- `lexer.c` realiza análise léxica e `parser.c` faz parsing descendente recursivo e geração do assembly.
- `symtab.c` separa símbolos por escopo e calcula parâmetros, locais e espaços de retorno.
- Registros de ativação usam `%rbp`/`%rsp`, static link em `+16(%rbp)` e parâmetros a partir de `+24(%rbp)`.
- O assembly é escrito em arquivo temporário e renomeado somente após sucesso, evitando substituir uma saída válida anterior.
- Tipos suportados: `integer`, `real`, procedimentos, funções e parâmetros `var`.

## Limitações

- A geração é específica para assembly x86-64 no formato GAS/Linux.
- Não há I/O de biblioteca Pascal completo, laços `for`, `case` ou `with`.
- Precisa de GCC/assembler compatível com GAS para montar o código gerado.
- Comentários começam com `{` e terminam com `}`.
