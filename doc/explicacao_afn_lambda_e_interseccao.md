# AFN lambda para AFN e interseção de autômatos

As opções **2** e **7** trabalham com as palavras que um autômato aceita. A opção 2 recebe uma máquina com movimentos lambda e constrói um AFN equivalente. A opção 7 recebe duas máquinas e constrói outra que aceita as palavras comuns às duas.

## 1. Opção 2 AFN lambda para AFN

### O que a conversão faz

Uma transição lambda permite mudar de estado sem consumir uma letra. Ao receber uma palavra, o autômato pode usar essas passagens antes da primeira letra, entre duas letras e depois da última.

A conversão incorpora essas possibilidades às transições comuns. O resultado deve aceitar as mesmas palavras da entrada. Em termos de linguagem, isso significa `L(entrada) = L(saída)`.

O AFN resultante pode ter vários destinos para a mesma letra. A conversão conserva os estados e o estado inicial, recalcula os finais e monta as novas setas dos símbolos.

### Como os dados ficam guardados

A estrutura interna `Automato` tem os seguintes campos.

| Campo | O que representa |
|---|---|
| `n` | Quantidade de estados, numerados de zero até n menos um. |
| `m` | Quantidade de símbolos do alfabeto. |
| `inicial` | Número do estado em que a leitura começa. |
| `alfabeto` | Caracteres que podem aparecer nas palavras. |
| `finais` | Vetor em que 1 marca um estado final e 0 marca os demais. |
| `delta` | Bloco de memória com as setas entre os estados. |

Para cada símbolo existe uma matriz de tamanho `n × n`. A matriz extra, de índice `m`, guarda as transições lambda. A macro `D(a,s,i,j)` acessa a célula que diz se existe uma seta de i até j com o símbolo de índice s.

Por exemplo, `D(a,0,1,2) = 1` registra uma seta de q1 para q2 com o primeiro símbolo do alfabeto. Como cada célula guarda a presença de uma seta, repetir a mesma transição mantém o valor 1.

A função `criar` usa `calloc` para reservar a memória já preenchida com zeros. A função `liberar` devolve essa memória ao final. Essa representação permite trabalhar com até 100 estados e 26 símbolos.

### Como funciona o algoritmo

A função `transformar` realiza três etapas.

1. **Calcula o fecho-lambda de cada estado.** O fecho reúne o próprio estado e todos os estados que ele alcança usando apenas lambda. A matriz `C(i,j)` guarda essa informação. O algoritmo de Warshall testa cada estado k como passagem intermediária. Se i alcança k e k alcança j, então i alcança j. Assim também são consideradas cadeias e ciclos de lambda.
2. **Recalcula os finais.** Se algum estado do fecho de q é final na entrada, q passa a ser final na saída. Isso permite aceitar quando basta seguir por lambda depois de terminar a palavra. A regra vale também para a palavra vazia.
3. **Calcula os destinos de cada letra.** Partindo do fecho da origem, o código percorre uma seta com aquela letra e reúne os destinos em `apos_simbolo`. Depois inclui o fecho de cada destino encontrado. O resultado reúne as possibilidades de antes e de depois do consumo da letra.

Uma forma de lembrar o cálculo é **lambda antes → uma letra → lambda depois**. Se E(q) representa o fecho de q, a definição formal é

```text
delta'(q, s) = união de E(r)
              para cada p em E(q)
              e cada r alcançado de p ao ler s

q é final na saída quando E(q) contém algum final da entrada.
```

Os laços têm papéis diferentes. `i` indica a origem que está sendo convertida, `s` indica o símbolo, `p` percorre o fecho da origem, `r` percorre os destinos após a letra e `j` percorre os estados alcançados por lambda depois dela.

### Exemplo passo a passo

Considere o alfabeto `{a,b}`, q0 inicial e q3 final.

```text
q0 --lambda--> q1 --a--> q2 --lambda--> q3
```

O fecho de q0 é `{q0,q1}`. A partir de q1, a letra `a` leva a q2. O fecho de q2 contém `{q2,q3}`. Portanto, na saída, ler `a` em q0 pode levar a q2 ou q3.

| Estado | Fecho-lambda | Destinos com a na saída | Final na saída |
|---|---|---|---|
| q0 | {q0,q1} | {q2,q3} | Não |
| q1 | {q1} | {q2,q3} | Não |
| q2 | {q2,q3} | {} | Sim |
| q3 | {q3} | {} | Sim |


Todos os destinos com `b` são vazios. A palavra `a` é aceita nas duas versões. A palavra vazia, `b` e `aa` são rejeitadas nas duas.

O q2 vira final porque já alcançava q3 sem ler outra letra. As setas de q0 incorporam a passagem inicial por lambda.

### Funções da opção 2

| Função | Responsabilidade |
|---|---|
| `transformar_afn_lambda_para_afn` | Entrada chamada pelo case 2. Coordena leitura, cálculo, exibição, exportação e liberação da memória. |
| `transformar` | Calcula fechos, finais e transições do AFN equivalente. |
| `criar` e `liberar` | Preparam e encerram o uso dos blocos de memória. |
| `cadastrar` | Recebe os dados digitados pelo usuário. |
| `linha` e `inteiro` | Leem as respostas do terminal e conferem o tamanho e os números. |
| `adicionar_simbolo` e `indice_simbolo` | Cadastram símbolos e localizam a matriz correspondente a cada caractere. |
| `numero_arquivo` e `ler_arquivo` | Validam os números e carregam o TXT da opção 2. |
| `ler_arquivo_json` e `ler_arquivo_json_caminho` | Recebem o caminho e selecionam o objeto a carregar do JSON. |
| `automato_json_para_automato` | Adapta os dados do leitor compartilhado para a estrutura deste módulo. Usa o primeiro estado inicial informado. |
| `conjunto` e `exibir` | Mostram finais, destinos e demais dados do autômato. |
| `gravar_afn` e `gravar_json` | Escrevem o resultado nos respectivos formatos. |
| `criar_arquivo_novo` e `oferecer_exportacao` | Criam o arquivo e coordenam a escolha de formato e nome. |

## 2. Opção 7 Interseção de autômatos

### O que a interseção faz

Uma palavra pertence à interseção quando **as duas máquinas a aceitam**. A definição é `L(resultado) = L(M1) ∩ L(M2)`.

Os exemplos do projeto tornam a regra fácil de conferir. M1, em `exemplo_interseccao_afn_m1.txt`, aceita palavras que terminam em `ab`. M2, em `exemplo_interseccao_afn_m2.txt`, aceita palavras que contêm `aa`.

| Palavra | M1 termina em ab | M2 contém aa | Interseção |
|---|---|---|---|
| Vazia | Rejeita | Rejeita | Rejeita |
| `ab` | Aceita | Rejeita | Rejeita |
| `aa` | Rejeita | Aceita | Rejeita |
| `aab` | Aceita | Aceita | Aceita |
| `aaab` | Aceita | Aceita | Aceita |
| `aaba` | Rejeita | Aceita | Rejeita |

### Como o código prepara as duas máquinas

A opção recebe AFNs sem lambda e também aceita AFDs, que são um caso particular de AFN. Para cada entrada, `determinizarAFNCompleto` transforma os conjuntos de estados em estados de um AFD e completa as transições que faltam com um estado poço.

Na estrutura `AFN` do projeto, os destinos são guardados em uma máscara de 64 bits. Cada bit corresponde a um estado. Por exemplo, a máscara binária `1010` representa o conjunto `{q1,q3}`. A operação `|` reúne destinos e preserva os bits que já estavam ligados. Isso explica o limite de 64 estados das entradas desta opção.

A determinização vem dos módulos compartilhados `conversor_AFN_para_AFD.c` e `complemento_afn.c`. A interseção reutiliza essa preparação e constrói o produto a partir dos dois AFDs obtidos.

### Como o produto de estados funciona

Cada estado do resultado corresponde a um par `(p,q)`. A primeira posição é o estado de M1 e a segunda é o estado de M2, depois de lerem as mesmas letras.

A função `intersectarAFDs` começa pelo par dos iniciais. Para cada símbolo, ela chama `passo` nas duas máquinas. O par dos dois destinos vira o próximo estado do resultado.

Os vetores `pares1` e `pares2` guardam os componentes de cada par. Se `pares1[4] = 2` e `pares2[4] = 3`, o estado q4 do resultado representa o par `(q2 de M1, q3 de M2)`.

A lista também funciona como uma fila. O índice `u` percorre os pares já descobertos e `r.n` cresce quando aparece um novo par. Isso é uma busca em largura, ou BFS. Somente os pares alcançáveis entram no resultado.

O critério de final aparece nesta linha do código.

```c
r.final[u] = p >= 0 && q >= 0 && a1->final[p] && a2->final[q];
```

Os testes de índice verificam se as duas posições existem. Os dois últimos termos exigem que ambas sejam finais. O operador `&&` representa o E lógico.

### Exemplo de construção com os arquivos do projeto

Depois de determinizar os dois AFNs de exemplo, a busca encontra estes pares. Os números dos componentes se referem aos AFDs determinizados exibidos em “Ver etapas da construção”.

| Estado do resultado | Par de estados | Com a | Com b | Final |
|---|---|---|---|---|
| q0 | (0,0) | q1 | q0 | Não |
| q1 | (1,1) | q2 | q3 | Não |
| q2 | (1,2) | q2 | q4 | Não |
| q3 | (2,0) | q1 | q0 | Não |
| q4 | (2,3) | q2 | q5 | Sim |
| q5 | (0,3) | q2 | q5 | Não |

Ao ler `aab`, o resultado percorre `q0 → q1 → q2 → q4`. O último estado é final porque M1 terminou em `ab` e M2 já encontrou `aa`.

A união dos alfabetos permite examinar todos os símbolos das duas entradas. Quando uma delas carece de um símbolo ou transição, `passo` retorna `-1`, representando um poço implícito. Esse componente permanece em rejeição nas próximas letras.

O produto é montado numa variável local `r`. A atribuição `*saida = r` ocorre depois da construção completa. Essa organização entrega a saída apenas no sucesso e permite que um chamador use a mesma estrutura como entrada e saída.

### Funções da opção 7

| Função | Responsabilidade |
|---|---|
| `menuInterseccaoAutomatos` | Entrada chamada pelo case 7. Carrega os operandos, prepara os AFDs e oferece testes, etapas e exportação. |
| `intersectarAFDs` | Constrói os pares alcançáveis e define as transições e os finais da interseção. |
| `intersectarAFNs` | Função pública para outros módulos. Valida e determiniza os AFNs antes de chamar a interseção de AFDs. |
| `valido` e `validoAFN` | Conferem os limites e a coerência das estruturas recebidas. |
| `passo` | Localiza o destino de uma letra em um AFD e trata a ausência de movimento. |
| `lerArquivo` | Carrega o TXT por etapas e valida os dados antes de entregar o AFN. |
| `lerEntrada` | Coordena a escolha entre teclado, TXT e JSON para M1 ou M2. |
| `descartarLinha` | Consome o restante de uma linha do terminal, inclusive o ENTER deixado por `scanf`. |
| `lerLinha` e `inteiro` | Leem linhas e validam tokens numéricos. |

O menu chama as duas determinizações diretamente para guardar `d1` e `d2`, usados depois na exibição das etapas e na simulação de palavras. A função pública `intersectarAFNs` oferece essa mesma preparação para um chamador que só precise obter o AFD resultante.

Após o produto, `converterAFDparaAFN` prepara a representação AFN equivalente e `minimizarAFD` calcula a versão reduzida. Esses resultados alimentam as escolhas de exportação. O produto admite até 100 estados, e a representação AFN equivalente depende do limite de 64 estados.


## Perguntas sobre a implementação

**Por que todo estado pertence ao próprio fecho-lambda?** Porque é possível permanecer nele sem consumir letra nem percorrer uma seta. Isso também considera o uso direto das transições comuns.

**Por que os finais mudam na opção 2?** Porque chegar a um estado que alcança um final só com lambda já permite terminar a palavra com aceitação.

**Por que determinizar os AFNs antes da interseção?** Cada estado determinizado representa um conjunto de possibilidades da máquina original. Assim o produto acompanha uma posição de cada AFD enquanto as duas máquinas leem a mesma palavra.

**Por que unir os alfabetos durante uma interseção?** Para examinar os símbolos que aparecem em qualquer entrada. A aceitação ainda exige que os dois componentes aceitem, conforme o teste com `&&`.

**Por que gerar somente pares alcançáveis?** Porque esses são os pares que uma leitura a partir dos iniciais pode visitar. O vetor que cresce durante a busca registra os novos pares a processar.

**O que significa retornar 1 ou 0?** Nas funções de operação e validação, 1 indica sucesso e 0 indica falha. A leitura `lerLinha` da opção 7 também usa -1 para informar uma linha longa.

**O que fazem `static`, `const` e o asterisco?** Uma função `static` neste contexto fica restrita ao próprio arquivo C. `const Automato *entrada` permite consultar a estrutura apontada pela entrada. Um ponteiro dá acesso a uma estrutura ou região de memória; ao escrever `*saida = r`, o código copia o resultado para a estrutura apontada pelo chamador.

