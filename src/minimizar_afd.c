/* ==========================================================================
   minimizar_afd.c - Minimizacao de AFD (algoritmo de Moore)

   Entrada : um AFD (struct AFD, ver afd.h), possivelmente parcial (com
             transicoes inexistentes, delta = -1) e/ou com estados
             inalcancaveis.
   Saida   : o AFD minimo equivalente (mesma linguagem, menor numero de
             estados), sempre COMPLETO e com o estado inicial renumerado
             para q0.

   Visao geral do algoritmo (detalhes em cada etapa, mais abaixo):
     1) completa o AFD com um estado morto (se faltar transicao);
     2) descobre quais estados sao alcancaveis a partir do inicial;
     3) agrupa estados equivalentes por refinamento de particoes (Moore);
     4) monta o novo AFD com uma classe de equivalencia por estado.
   ========================================================================== */

#include "minimizar_afd.h"
#include "commons.h"
#include "exportar_automato.h"
#include "json_reader.h"
#include <stdio.h>
#include <string.h>


/* --------------------------------------------------------------------------
   alcancaveis: busca em profundidade (DFS) a partir do estado 's'.

   Preenche alc[x] = 1 para todo estado x que pode ser atingido partindo de
   's' (inclusive o proprio 's'). Quem chama deve passar 'alc' zerado.

   Como funciona: se 's' ja foi marcado, para (evita loop em ciclos);
   senao marca 's' e visita recursivamente o destino de cada simbolo.

   Particularidades:
   - E recursiva, mas a profundidade nunca passa de MAX_ESTADOS (100), entao
     nao ha risco de estouro de pilha.
   - Pressupoe AFD COMPLETO: nenhum delta[s][c] pode ser -1 (senao
     acessaria alc[-1]). Por isso so e chamada depois do passo 1 de
     minimizarAFD, que completa o automato.
   -------------------------------------------------------------------------- */
static void alcancaveis(const AFD *a, int s, int *alc) {
  if (alc[s])
    return;
  alc[s] = 1;
  for (int c = 0; c < a->m; c++)
    alcancaveis(a, a->delta[s][c], alc);
}

/* --------------------------------------------------------------------------
   minimizarAFD: minimiza 'entrada' e grava o resultado em 'saida'.

   Retorna 1 se deu certo; 0 se a entrada e invalida (validarAFD) ou se nao
   cabe o estado morto extra (limite MAX_ESTADOS).

   Particularidades gerais:
   - 'entrada' nao e alterada: o trabalho e feito numa copia local ('a').
     Por isso tambem e seguro chamar com saida == entrada.
   - A saida e sempre completa. Se o AFD original era parcial, o estado
     morto aparece no resultado (desde que seja alcancavel).
   - So as linhas 0..n-1 de saida->delta/final sao preenchidas; o resto da
     struct fica sem inicializar.
   -------------------------------------------------------------------------- */
int minimizarAFD(const AFD *entrada, AFD *saida) {
  /* Rejeita entrada mal formada (n, m, alfabeto repetido, estados fora do
     intervalo...). Sem isso, indices invalidos corromperiam a memoria. */
  if (validarAFD(entrada) != NULL)
    return 0;
  AFD a = *entrada; /* copia de trabalho */

  /* 1) Completa o AFD com um estado morto, se faltar transicao
        ------------------------------------------------------------
        Moore so funciona em AFD completo, pois compara "para qual classe
        cada simbolo leva". Cada transicao ausente (-1) passa a ir para um
        novo estado 'morto' (nao final, com laco em todos os simbolos).
        Ele ganha o indice a.n, logo depois do ultimo estado original.

        Detalhe: se so houver transicoes ausentes em estados inalcancaveis,
        o morto e criado mas nunca e alcancado; o passo 2 o ignora e ele
        nao aparece na saida. */
  int faltando = 0;
  for (int i = 0; i < a.n; i++)
    for (int c = 0; c < a.m; c++)
      if (a.delta[i][c] < 0)
        faltando = 1;

  if (faltando) {
    /* sem espaco para mais um estado (os leitores limitam n a 99, entao
       na pratica isso nao acontece, mas protege o vetor) */
    if (a.n >= MAX_ESTADOS)
      return 0;
    int morto = a.n;
    a.final[morto] = 0;
    for (int c = 0; c < a.m; c++)
      a.delta[morto][c] = morto;
    for (int i = 0; i < a.n; i++)
      for (int c = 0; c < a.m; c++)
        if (a.delta[i][c] < 0)
          a.delta[i][c] = morto;
    a.n++;
  }

  /* 2) Remove estados inalcancaveis (apenas ignora nos passos seguintes)
        ------------------------------------------------------------
        alc[i] = 1 se o estado i pode ser atingido a partir do inicial.
        Os inalcancaveis NAO sao apagados da struct: os passos 3 e 4 apenas
        pulam os estados com alc[i] == 0. Como um estado alcancavel so leva
        a estados alcancaveis, nunca se le informacao de um inalcancavel. */
  int alc[MAX_ESTADOS] = {0};
  alcancaveis(&a, a.inicial, alc);

  /* 3) Refinamento de particoes (Moore).
        Comeca com {finais} e {nao finais}; separa estados cujas
        transicoes levam a classes diferentes, ate nada mudar.
        ------------------------------------------------------------
        cls[i]  = classe atual do estado i
        nova[i] = classe de i na rodada que esta sendo calculada
        nc      = quantidade de classes apos a rodada
        anterior = nc da rodada anterior (criterio de parada)

        Ideia: dois estados estao na mesma classe se, para toda palavra, ou
        os dois aceitam ou os dois rejeitam. Parte-se do que se distingue
        com a palavra vazia (final x nao final) e, a cada rodada, separa-se
        i de j quando algum simbolo leva i e j a classes diferentes. */
  int cls[MAX_ESTADOS], nova[MAX_ESTADOS];
  int nc = 0, anterior = -1;

  /* particao inicial: classe 1 = estados finais, classe 0 = nao finais
     (final[] vale 0 ou 1) */
  for (int i = 0; i < a.n; i++)
    cls[i] = a.final[i];

  while (1) {
    nc = 0;
    for (int i = 0; i < a.n; i++) {
      if (!alc[i])
        continue;
      nova[i] = -1;
      /* Procura um estado j anterior a i que "seja igual" a i: mesma classe
         de antes E, para cada simbolo, destino na mesma classe. Se achar,
         i entra na classe nova de j. */
      for (int j = 0; j < i && nova[i] == -1; j++) {
        if (!alc[j] || cls[j] != cls[i])
          continue;
        int igual = 1;
        for (int c = 0; c < a.m; c++)
          if (cls[a.delta[i][c]] != cls[a.delta[j][c]])
            igual = 0;
        if (igual)
          nova[i] = nova[j];
      }
      /* ninguem igual antes de i: i abre uma classe nova */
      if (nova[i] == -1)
        nova[i] = nc++;
    }
    for (int i = 0; i < a.n; i++)
      if (alc[i])
        cls[i] = nova[i];
    /* Criterio de parada: a particao so pode ser REFINADA (classes so se
       dividem, nunca se juntam). Logo, se o numero de classes nao mudou,
       a particao e a mesma e o algoritmo estabilizou. */
    if (nc == anterior)
      break;
    anterior = nc;
  }
  /* Observacoes sobre o laco acima:
     - A 1a rodada nunca para (anterior = -1), entao ha sempre pelo menos 2
       rodadas; a ultima apenas confirma que nada mudou.
     - As classes sao renumeradas em cada rodada, na ordem do primeiro
       estado (por indice) que aparece em cada uma: ficam sempre em 0..nc-1.
     - cls[] de estados inalcancaveis fica desatualizado, mas nunca e lido
       (ver passo 2).
     - Custo: no maximo ~n rodadas, cada uma O(n^2 * m); para n <= 100 e
       instantaneo. (Hopcroft seria mais rapido, mas nao compensa aqui.) */

  /* 4) Monta o AFD minimizado, com o estado inicial renumerado para q0
        ------------------------------------------------------------
        Cada classe vira um estado da saida. novoId[k] diz qual e o numero,
        na saida, da classe k. A classe do estado inicial recebe o 0; as
        demais recebem 1, 2, ... na ordem do menor estado original de cada
        classe. */
  int novoId[MAX_ESTADOS];
  for (int k = 0; k < nc; k++)
    novoId[k] = -1;
  int prox = 0;
  novoId[cls[a.inicial]] = prox++;
  for (int i = 0; i < a.n; i++)
    if (alc[i] && novoId[cls[i]] == -1)
      novoId[cls[i]] = prox++;

  saida->n = nc;
  saida->m = a.m;
  saida->inicial = 0;
  for (int c = 0; c < a.m; c++)
    saida->alfabeto[c] = a.alfabeto[c];
  for (int k = 0; k < nc; k++)
    saida->final[k] = 0;

  /* Copia final e transicoes de cada estado alcancavel para a linha da sua
     classe. Todos os estados de uma classe tem a mesma finalidade e levam
     as mesmas classes (garantido pelo passo 3), entao tanto faz qual deles
     "escreve" a linha: o ultimo visitado prevalece, com o mesmo valor. */
  for (int i = 0; i < a.n; i++) {
    if (!alc[i])
      continue;
    int k = novoId[cls[i]];
    saida->final[k] = a.final[i];
    for (int c = 0; c < a.m; c++)
      saida->delta[k][c] = novoId[cls[a.delta[i][c]]];
  }
  return 1;
}

/* --------------------------------------------------------------------------
   menuMinimizarAFD: tela do menu "4 - Minimizar AFD" (chamada pelo main).

   Fluxo: escolhe a origem do AFD (teclado, .txt ou .json) -> le -> valida
   -> minimiza -> imprime original e minimizado -> oferece exportar.

   Tratamento de erros:
   - falha na leitura (nao e AFD, arquivo invalido etc.): a funcao de
     leitura ja imprimiu o motivo; aqui so se limpa o buffer e se espera
     ENTER antes de voltar ao menu.
   - AFD invalido ou sem espaco: imprime a mensagem e tambem volta ao menu.

   Particularidades:
   - Opcao invalida no primeiro scanf cai no modo "Digitar" (opcao 1), sem
     limpar o que foi digitado; o texto restante e lido como se fosse o
     AFD e a leitura falha com mensagem de erro.
   - Na opcao 2, um nome contendo ".json" tambem e lido como JSON.
   - Se o JSON tiver 2 automatos, lerAFDJson (indice 0) pergunta qual usar.
   - Os blocos "while ((ch = getchar()) != '\n' ...)" descartam o ENTER que
     o scanf deixa no buffer; sem isso o pausarTela() (que usa fgets)
     retornaria na hora, sem esperar o usuario.
   -------------------------------------------------------------------------- */
void menuMinimizarAFD(void) {
  AFD original, minimo;

  limparTela();
  imprimirCabecalho("MINIMIZAR AFD");

  int opcao, ok;
  char nome[256];

  printf("Como deseja informar o AFD?\n");
  printf("1 - Digitar\n");
  printf("2 - Ler de arquivo .txt\n");
  printf("3 - Ler de arquivo .json\n");
  printf("Opcao: ");
  if (scanf("%d", &opcao) != 1)
    opcao = 1;

  if (opcao == 2) {
    printf("Nome do arquivo (ex: exemplo_afd.txt): ");
    scanf("%255s", nome);
    if (strstr(nome, ".json") != NULL) {
      ok = lerAFDJson(nome, &original, 0);
    } else {
      ok = lerAFDArquivo(nome, &original);
    }
  } else if (opcao == 3) {
    printf("Nome do arquivo .json (ex: exemplo_leitura.json): ");
    scanf("%255s", nome);
    ok = lerAFDJson(nome, &original, 0);
  } else {
    printf("\n");
    ok = lerAFD(&original);
  }

  if (!ok) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF)
      ;
    pausarTela();
    return;
  }

  /* Valida antes de minimizar para poder dizer o motivo exato; sem isso, um
     AFD invalido apareceria como "limite de estados" (minimizarAFD devolve
     0 nos dois casos). */
  const char *erro = validarAFD(&original);
  if (erro != NULL || !minimizarAFD(&original, &minimo)) {
    if (erro != NULL)
      printf("AFD invalido: %s\n", erro);
    else
      printf("Nao foi possivel minimizar (limite de estados).\n");
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF)
      ;
    pausarTela();
    return;
  }

  printf("\n--- AFD original ---\n");
  imprimirAFD(&original);
  /* Se o original era parcial, aparece "delta(qX, s) = -" aqui; no minimizado
     nao ha "-", pois ele e sempre completo. */
  printf("\n--- AFD minimizado ---\n");
  imprimirAFD(&minimo);

  int op_exp = 0;
  do {
    printf("\nDeseja exportar algum automato desta operacao?\n");
    printf("1 - Exportar AFD original (.txt / .json)\n");
    printf("2 - Exportar AFD minimizado (resultado) (.txt / .json)\n");
    printf("0 - Nao exportar / Voltar\n");
    printf("Opcao: ");
    if (scanf("%d", &op_exp) != 1) {
      int ch;
      while ((ch = getchar()) != '\n' && ch != EOF)
        ;
      break;
    }
    if (op_exp == 1)
      oferecerExportacaoAFD(&original, "afd_original");
    else if (op_exp == 2)
      oferecerExportacaoAFD(&minimo, "afd_minimizado");
  } while (op_exp != 0);

  /* limpa o ENTER que sobrou do scanf para o pausarTela funcionar */
  int ch;
  while ((ch = getchar()) != '\n' && ch != EOF)
    ;
  pausarTela();
}