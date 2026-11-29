#include "conversor_AFN_para_AFD.h"
#include "commons.h"
#include "exportar_automato.h"
#include "json_reader.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int obterIndiceSimbolo(const AFN *a, char c) {
  for (int i = 0; i < a->m; i++) {
    if (a->alfabeto[i] == c)
      return i;
  }
  return -1;
}

/*
 * Adiciona a transicao nao-deterministica: origem --sim--> destino.
 * No AFN, o conjunto de destinos e representado por uma mascara de bits (bitmask):
 * o bit 'd' e ligado via operacao bitwise OR: (1ULL << d).
 */
static int adicionarTransicao(AFN *a, int o, char sim, int d) {
  int s = obterIndiceSimbolo(a, sim);
  if (o < 0 || o >= a->n || d < 0 || d >= a->n) {
    printf("Estado fora do intervalo em: %d %c %d\n", o, sim, d);
    return 0;
  }
  if (s < 0) {
    printf("Simbolo '%c' nao pertence ao alfabeto.\n", sim);
    return 0;
  }
  /* Ativa o bit correspondente ao estado destino 'd' */
  a->trans[o][s] |= (1ULL << d);
  return 1;
}

static void inicializarAFN(AFN *a) {
  a->n = 0;
  a->m = 0;
  a->inicial = 0;
  a->finais_mask = 0;
  for (int i = 0; i < MAX_ESTADOS; i++) {
    a->final[i] = 0;
    for (int j = 0; j < MAX_SIMBOLOS; j++) {
      a->trans[i][j] = 0;
    }
  }
}

int lerAFN(AFN *a) {
  inicializarAFN(a);
  int nf, fin;

  printf("Quantidade de estados (estados serao 0..n-1): ");
  if (scanf("%d", &a->n) != 1 || a->n < 1 || a->n > MAX_AFN_ESTADOS) {
    printf("Quantidade de estados invalida (1 a %d).\n", MAX_AFN_ESTADOS);
    return 0;
  }

  printf("Tamanho do alfabeto: ");
  if (scanf("%d", &a->m) != 1 || a->m < 1 || a->m > MAX_SIMBOLOS) {
    printf("Tamanho de alfabeto invalido (1 a %d).\n", MAX_SIMBOLOS);
    return 0;
  }

  printf("Simbolos (separados por espaco): ");
  for (int s = 0; s < a->m; s++) {
    if (scanf(" %c", &a->alfabeto[s]) != 1) {
      printf("Erro ao ler o alfabeto.\n");
      return 0;
    }
  }

  printf("Estado inicial: ");
  if (scanf("%d", &a->inicial) != 1 || a->inicial < 0 || a->inicial >= a->n) {
    printf("Estado inicial invalido.\n");
    return 0;
  }

  printf("Quantidade de estados finais: ");
  if (scanf("%d", &nf) != 1 || nf < 0 || nf > a->n) {
    printf("Quantidade de finais invalida.\n");
    return 0;
  }
  if (nf > 0)
    printf("Estados finais: ");
  for (int i = 0; i < nf; i++) {
    if (scanf("%d", &fin) != 1 || fin < 0 || fin >= a->n) {
      printf("Estado final invalido.\n");
      return 0;
    }
    a->final[fin] = 1;
    a->finais_mask |= (1ULL << fin);
  }

  int qtd;
  printf("Quantidade de transicoes: ");
  if (scanf("%d", &qtd) != 1 || qtd < 0) {
    printf("Quantidade de transicoes invalida.\n");
    return 0;
  }
  if (qtd > 0)
    printf("Digite cada transicao como: origem simbolo destino (ex: 0 a 1)\n");
  for (int t = 0; t < qtd; t++) {
    int o, d;
    char sim;
    printf("Transicao %d: ", t + 1);
    if (scanf("%d %c %d", &o, &sim, &d) != 3 || !adicionarTransicao(a, o, sim, d))
      return 0;
  }
  return 1;
}

static int lerLinhaUtil(FILE *f, char *buf, int max) {
  while (fgets(buf, max, f) != NULL) {
    buf[strcspn(buf, "\r\n")] = '\0';
    char *p = buf;
    while (*p && isspace((unsigned char)*p))
      p++;
    if (*p == '\0' || *p == '#' || (*p == '/' && *(p + 1) == '/'))
      continue;
    if (p != buf)
      memmove(buf, p, strlen(p) + 1);
    return 1;
  }
  return 0;
}

int lerAFNArquivo(const char *nome, AFN *a) {
  if (nome && strstr(nome, ".json") != NULL) {
    return lerAFNJson(nome, a, 0);
  }
  FILE *f = fopen(nome, "r");
  if (!f) {
    printf("Nao foi possivel abrir o arquivo '%s'.\n", nome);
    return 0;
  }

  inicializarAFN(a);
  char buf[512];

  /* 1) Quantidade de estados e tamanho do alfabeto */
  if (!lerLinhaUtil(f, buf, sizeof(buf))) {
    fclose(f);
    return 0;
  }
  int n_val = 0, m_val = 0;
  int lidos = sscanf(buf, "%d %d", &n_val, &m_val);
  if (lidos < 1 || n_val < 1 || n_val > MAX_AFN_ESTADOS) {
    fclose(f);
    return 0;
  }
  a->n = n_val;
  if (lidos == 2 && m_val >= 1 && m_val <= MAX_SIMBOLOS)
    a->m = m_val;

  /* 2) Simbolos do alfabeto */
  if (!lerLinhaUtil(f, buf, sizeof(buf))) {
    fclose(f);
    return 0;
  }
  char *tok = strtok(buf, " \t,");
  int count = 0;
  while (tok && count < MAX_SIMBOLOS) {
    a->alfabeto[count++] = tok[0];
    tok = strtok(NULL, " \t,");
  }
  if (a->m == 0)
    a->m = count;

  /* 3) Estado inicial */
  if (!lerLinhaUtil(f, buf, sizeof(buf)) || sscanf(buf, "%d", &a->inicial) != 1 ||
      a->inicial < 0 || a->inicial >= a->n) {
    fclose(f);
    return 0;
  }

  /* 4) Finais: qtd_finais f1 f2 ... */
  if (!lerLinhaUtil(f, buf, sizeof(buf))) {
    fclose(f);
    return 0;
  }
  int nf = 0;
  tok = strtok(buf, " \t,");
  if (tok) {
    nf = atoi(tok);
    for (int i = 0; i < nf; i++) {
      tok = strtok(NULL, " \t,");
      if (!tok)
        break;
      int fin = atoi(tok);
      if (fin >= 0 && fin < a->n) {
        a->final[fin] = 1;
        a->finais_mask |= (1ULL << fin);
      }
    }
  }

  /* 5) Transicoes ate EOF */
  while (lerLinhaUtil(f, buf, sizeof(buf))) {
    tok = strtok(buf, " \t,");
    if (!tok)
      continue;
    int o = atoi(tok);

    tok = strtok(NULL, " \t,");
    if (!tok)
      continue;
    char sim = tok[0];

    while ((tok = strtok(NULL, " \t,")) != NULL) {
      if (strcmp(tok, "-") == 0)
        continue;
      adicionarTransicao(a, o, sim, atoi(tok));
    }
  }

  fclose(f);
  return 1;
}

static void imprimirSubconjunto(uint64_t mask, int n) {
  if (mask == 0) {
    printf("{ }");
    return;
  }
  printf("{");
  int prim = 1;
  for (int e = 0; e < n; e++) {
    if (mask & (1ULL << e)) {
      if (!prim)
        printf(",");
      printf("q%d", e);
      prim = 0;
    }
  }
  printf("}");
}

void imprimirAFN(const AFN *a) {
  printf("Estados   : %d (q0..q%d)\n", a->n, a->n - 1);
  printf("Alfabeto  : ");
  for (int s = 0; s < a->m; s++)
    printf("%c ", a->alfabeto[s]);
  printf("\nInicial   : q%d\n", a->inicial);
  printf("Finais    : ");
  for (int i = 0; i < a->n; i++)
    if (a->final[i])
      printf("q%d ", i);
  printf("\nTransicoes:\n");
  for (int i = 0; i < a->n; i++) {
    for (int s = 0; s < a->m; s++) {
      printf("  delta(q%d, %c) = ", i, a->alfabeto[s]);
      imprimirSubconjunto(a->trans[i][s], a->n);
      printf("\n");
    }
  }
}

/*
 * ==============================================================================
 * ALGORITMO: CONVERSOR AFN PARA AFD (CONSTRUCAO DE SUBCONJUNTOS / POWERSET)
 * ==============================================================================
 * Teoria:
 *   Em um AFN, a partir de um estado e lendo um simbolo, e possivel atingir zero,
 *   um ou multiplos estados simultaneamente.
 *   O Algoritmo de Construcao de Subconjuntos (Subset Construction) converte esse
 *   comportamento em um AFD deterministico equivalente onde:
 *     1. Cada estado no AFD representa um subconjunto de estados do AFN.
 *        Se o AFN tem N estados, ha no maximo 2^N subconjuntos possiveis (potencia).
 *     2. Representacao computacional: cada subconjunto e codificado como uma mascara
 *        de bits (uint64_t sub[k]), onde o bit 'e' ativo indica que q_e in subconjunto.
 *     3. Estado Inicial do AFD: subconjunto contendo apenas o estado inicial do AFN {q0}.
 *     4. Transicao no AFD: para um subconjunto S e simbolo 'a', o novo estado e a uniao
 *        das transicoes de todos os elementos de S com 'a':
 *           delta_AFD(S, a) = U_{e in S} delta_AFN(e, a)
 *     5. Estados Finais do AFD: qualquer subconjunto que contenha pelo menos um estado
 *        final do AFN e marcado como estado final no AFD (S intersect F_AFN != vazio).
 *     6. Exploracao via BFS: processa apenas os subconjuntos efetivamente alcancaveis
 *        a partir do estado inicial, evitando gerar estados inuteis.
 * ==============================================================================
 */
int converterAFNparaAFD(const AFN *afn, AFD *dfa) {
  /* Inicializa dados basicos do AFD resultante */
  dfa->n = 0;
  dfa->m = afn->m;
  dfa->inicial = 0;
  for (int s = 0; s < afn->m; s++)
    dfa->alfabeto[s] = afn->alfabeto[s];

  /* Inicializa matriz de transicoes delta com -1 (transicao indefinida/sem destino) */
  for (int i = 0; i < MAX_ESTADOS; i++) {
    dfa->final[i] = 0;
    for (int s = 0; s < afn->m; s++)
      dfa->delta[i][s] = -1;
  }

  /* sub[k] guarda a bitmask do subconjunto de estados do AFN representado pelo estado k do AFD */
  uint64_t sub[MAX_ESTADOS];

  /* --------------------------------------------------------------------------
   * PASSO 1: Criar o estado inicial do AFD correspondente a {afn->inicial}
   * -------------------------------------------------------------------------- */
  uint64_t mask_ini = (1ULL << afn->inicial);
  sub[0] = mask_ini;
  dfa->n = 1;

  /* Se o estado inicial do AFN for final, o estado 0 do AFD tambem e final */
  dfa->final[0] = (mask_ini & afn->finais_mask) ? 1 : 0;

  /* Fila para processamento dos subconjuntos alcancaveis em ordem BFS */
  int fila[MAX_ESTADOS];
  int ini = 0, fim = 0;
  fila[fim++] = 0; /* Enfileira o estado inicial */

  /* --------------------------------------------------------------------------
   * PASSO 2: Loop BFS - expandir transicoes para cada subconjunto descoberto
   * -------------------------------------------------------------------------- */
  while (ini < fim) {
    int u = fila[ini++];       /* Indice do estado do AFD sendo processado */
    uint64_t mask_u = sub[u];  /* Subconjunto de estados do AFN que 'u' representa */

    /* Para cada simbolo do alfabeto: calcular uniao dos destinos no AFN */
    for (int j = 0; j < afn->m; j++) {
      uint64_t dest = 0; /* Acumula o subconjunto de estados destinos (uniao) */

      /* Para cada estado 'e' presente no subconjunto mask_u */
      for (int e = 0; e < afn->n; e++) {
        if (mask_u & (1ULL << e)) {
          /* Operacao de uniao de conjuntos usando bitwise OR */
          dest |= afn->trans[e][j];
        }
      }

      /* Se nao ha transicoes definidas para nenhum estado com esse simbolo (conjunto vazio) */
      if (dest == 0)
        continue;

      /* Verifica se esse subconjunto de estados 'dest' ja foi criado anteriormente no AFD */
      int idx = -1;
      for (int k = 0; k < dfa->n; k++) {
        if (sub[k] == dest) {
          idx = k; /* Subconjunto ja existe sob o rotulo de estado 'k' */
          break;
        }
      }

      /* Se e um subconjunto novo, registra como um novo estado no AFD */
      if (idx == -1) {
        if (dfa->n >= MAX_ESTADOS)
          return 0; /* Limite de estados do AFD excedido */

        idx = dfa->n++;
        sub[idx] = dest;

        /* CRITERIO DE ACEITACAO:
         * Se o subconjunto contiver ao menos um estado final do AFN,
         * o novo estado do AFD sera final (dest & finais_mask != 0). */
        dfa->final[idx] = (dest & afn->finais_mask) ? 1 : 0;

        /* Adiciona o novo estado na fila para explorar suas transicoes posteriormente */
        fila[fim++] = idx;
      }

      /* Registra a transicao deterministica no AFD: delta_AFD(u, j) = idx */
      dfa->delta[u][j] = idx;
    }
  }

  return 1; /* Conversao realizada com sucesso */
}

void menuConversorAFNparaAFD(void) {
  AFN afn;
  AFD dfa;

  limparTela();
  imprimirCabecalho("CONVERSOR AFN PARA AFD");

  int opcao, ok;
  char nome[256];

  printf("Como deseja informar o AFN?\n");
  printf("1 - Digitar\n");
  printf("2 - Ler de arquivo .txt\n");
  printf("3 - Ler de arquivo .json\n");
  printf("Opcao: ");
  if (scanf("%d", &opcao) != 1)
    opcao = 1;

  if (opcao == 2) {
    printf("Nome do arquivo (ex: exemplo_afn.txt): ");
    scanf("%255s", nome);
    if (strstr(nome, ".json") != NULL) {
      ok = lerAFNJson(nome, &afn, 0);
    } else {
      ok = lerAFNArquivo(nome, &afn);
    }
  } else if (opcao == 3) {
    printf("Nome do arquivo .json (ex: exemplo_leitura.json): ");
    scanf("%255s", nome);
    ok = lerAFNJson(nome, &afn, 0);
  } else {
    printf("\n");
    ok = lerAFN(&afn);
  }

  if (!ok) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF)
      ;
    pausarTela();
    return;
  }

  if (!converterAFNparaAFD(&afn, &dfa)) {
    printf("Nao foi possivel converter (limite de estados do AFD excedido).\n");
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF)
      ;
    pausarTela();
    return;
  }

  printf("\n--- AFN original ---\n");
  imprimirAFN(&afn);
  printf("\n--- AFD convertido ---\n");
  imprimirAFD(&dfa);

  int op_exp = 0;
  do {
    printf("\nDeseja exportar algum automato desta operacao?\n");
    printf("1 - Exportar AFN original (.txt / .json)\n");
    printf("2 - Exportar AFD convertido (resultado) (.txt / .json)\n");
    printf("0 - Nao exportar / Voltar\n");
    printf("Opcao: ");
    if (scanf("%d", &op_exp) != 1) {
      int ch;
      while ((ch = getchar()) != '\n' && ch != EOF)
        ;
      break;
    }
    if (op_exp == 1)
      oferecerExportacaoAFN(&afn, "afn_original");
    else if (op_exp == 2)
      oferecerExportacaoAFD(&dfa, "afd_convertido");
  } while (op_exp != 0);

  int ch;
  while ((ch = getchar()) != '\n' && ch != EOF)
    ;
  pausarTela();
}