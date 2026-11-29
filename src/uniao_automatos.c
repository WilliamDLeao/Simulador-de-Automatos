#include "uniao_automatos.h"
#include "commons.h"
#include "exportar_automato.h"
#include "minimizar_afd.h"
#include "json_reader.h"
#include <stdio.h>
#include <string.h>

/*
 * ==============================================================================
 * ALGORITMO: UNIAO DE AUTOMATOS FINITOS DETERMINISTICOS (AFDs)
 * ==============================================================================
 * Teoria:
 *   Dados dois AFDs M1 = (Q1, Sigma1, delta1, q0_1, F1) e
 *              M2 = (Q2, Sigma2, delta2, q0_2, F2),
 *   a uniao L(M) = L(M1) U L(M2) e construida pelo produto cartesiano dos estados:
 *     - Estados do produto: pares (p, q), onde p in Q1 e q in Q2.
 *     - Alfabeto unificado: Sigma = Sigma1 U Sigma2.
 *     - Estado inicial: (q0_1, q0_2).
 *     - Estados finais da uniao: (p, q) e final se e somente se p in F1 OU q in F2.
 *     - Funcao de transicao: delta((p, q), c) = (delta1(p, c), delta2(q, c)).
 *
 *   Para evitar gerar todos os |Q1| x |Q2| estados (muitos dos quais podem ser
 *   inalcancaveis), utilizamos uma busca em largura (BFS) a partir do par inicial.
 *   Transicoes indefinidas ou simbolos que existem apenas em um dos alfabetos
 *   sao direcionados para um "estado morto/poco" virtual (indice a->n).
 * ==============================================================================
 */

/* Retorna o proximo estado de 'a' com o simbolo 'c', tratando estado morto/poco */
static int proximoEstado(const AFD *a, int p, char c) {
  /* Se o estado já é o estado morto (índice a->n) ou inválido, permanece nele */
  if (p < 0 || p >= a->n)
    return a->n; /* Estado morto */

  /* Procura o símbolo 'c' no alfabeto do automato */
  for (int s = 0; s < a->m; s++) {
    if (a->alfabeto[s] == c) {
      int d = a->delta[p][s];
      /* Se a transição existir, retorna o destino; caso contrário, vai para o estado morto */
      return (d >= 0 && d < a->n) ? d : a->n;
    }
  }
  return a->n; /* Simbolo nao presente no alfabeto deste automato -> estado morto */
}

int unirAFDs(const AFD *a1, const AFD *a2, AFD *saida) {
  if (!a1 || !a2 || !saida)
    return 0;

  /* --------------------------------------------------------------------------
   * PASSO 1: Unificacao dos alfabetos (Sigma = Sigma1 U Sigma2)
   * Garante que o AFD resultante reconheca simbolos de ambos os automatos.
   * -------------------------------------------------------------------------- */
  char alf[MAX_SIMBOLOS];
  int m = 0;
  for (int i = 0; i < a1->m; i++)
    alf[m++] = a1->alfabeto[i];

  for (int i = 0; i < a2->m; i++) {
    int existe = 0;
    for (int k = 0; k < m; k++) {
      if (alf[k] == a2->alfabeto[i]) {
        existe = 1;
        break;
      }
    }
    if (!existe) {
      if (m >= MAX_SIMBOLOS)
        return 0;
      alf[m++] = a2->alfabeto[i];
    }
  }

  /* --------------------------------------------------------------------------
   * PASSO 2: Mapeamento de pares (p, q) -> ID do novo estado no AFD da uniao
   * mapa[p][q] armazena o indice (0 .. saida->n - 1) atribuido ao par (p, q).
   * O indice 'a->n' representa o estado morto (por isso a dimensao + 1).
   * -------------------------------------------------------------------------- */
  int mapa[MAX_ESTADOS + 1][MAX_ESTADOS + 1];
  for (int i = 0; i <= a1->n; i++) {
    for (int j = 0; j <= a2->n; j++) {
      mapa[i][j] = -1;
    }
  }

  /* Filas para BFS dos componentes dos pares: qp armazena p, qq armazena q */
  int qp[MAX_ESTADOS], qq[MAX_ESTADOS];
  int ini = 0, fim = 0;

  /* Inicializacao do AFD de saida */
  saida->n = 0;
  saida->m = m;
  saida->inicial = 0;
  for (int s = 0; s < m; s++)
    saida->alfabeto[s] = alf[s];

  for (int i = 0; i < MAX_ESTADOS; i++) {
    saida->final[i] = 0;
    for (int s = 0; s < MAX_SIMBOLOS; s++)
      saida->delta[i][s] = -1;
  }

  /* Registra o estado inicial da uniao: par (q0_1, q0_2) */
  mapa[a1->inicial][a2->inicial] = saida->n++;
  qp[fim] = a1->inicial;
  qq[fim] = a2->inicial;
  fim++;

  /* --------------------------------------------------------------------------
   * PASSO 3: BFS (Busca em Largura) para construir apenas estados alcancaveis
   * -------------------------------------------------------------------------- */
  while (ini < fim) {
    int u = ini++;
    int p = qp[u], q = qq[u];

    /* CRITERIO DE ACEITACAO DA UNIAO:
     * O par (p, q) aceita se a palavra e aceita por M1 OU por M2.
     * Logo, se p in F1 OU q in F2, o estado u no AFD resultante e final. */
    int f1 = (p < a1->n && a1->final[p]);
    int f2 = (q < a2->n && a2->final[q]);
    saida->final[u] = (f1 || f2) ? 1 : 0;

    /* Para cada simbolo do alfabeto unificado, calcula a transicao paralela */
    for (int s = 0; s < m; s++) {
      int np = proximoEstado(a1, p, alf[s]);
      int nq = proximoEstado(a2, q, alf[s]);

      /* Se o par destino (np, nq) ainda nao foi descoberto, cria um novo estado */
      if (mapa[np][nq] == -1) {
        if (saida->n >= MAX_ESTADOS)
          return 0; /* Limite de capacidade excedido */
        int id = saida->n++;
        mapa[np][nq] = id;
        qp[fim] = np;
        qq[fim] = nq;
        fim++;
      }
      /* Define a transicao deterministica delta(u, alf[s]) = (np, nq) */
      saida->delta[u][s] = mapa[np][nq];
    }
  }

  return 1;
}

static int lerAutomatoOpcao(const char *rotulo, AFD *a) {
  int op;
  char nome[256];
  printf("\nComo deseja informar o %s?\n", rotulo);
  printf("1 - Digitar\n");
  printf("2 - Ler de arquivo .txt\n");
  printf("3 - Ler de arquivo .json\n");
  printf("Opcao: ");
  if (scanf("%d", &op) != 1)
    op = 1;

  if (op == 2) {
    printf("Nome do arquivo: ");
    scanf("%255s", nome);
    if (strstr(nome, ".json") != NULL) {
      return lerAFDJson(nome, a, 0);
    }
    return lerAFDArquivo(nome, a);
  } else if (op == 3) {
    printf("Nome do arquivo .json: ");
    scanf("%255s", nome);
    return lerAFDJson(nome, a, 0);
  }
  printf("\n");
  return lerAFD(a);
}

void menuUniaoAutomatos(void) {
  AFD a1, a2, uniao, min;

  limparTela();
  imprimirCabecalho("UNIAO DE AUTOMATOS (AFD)");

  printf("Como deseja carregar os automatos para a uniao?\n");
  printf("1 - Ler ambos de um unico arquivo .json (ex: exemplo_leitura.json)\n");
  printf("2 - Informar AFD 1 e AFD 2 separadamente (teclado / .txt / .json)\n");
  printf("Opcao: ");
  int modo = 1;
  if (scanf("%d", &modo) != 1)
    modo = 1;

  int ok = 0;
  if (modo == 1) {
    char nome[256];
    printf("Nome do arquivo .json (ex: exemplo_leitura.json): ");
    scanf("%255s", nome);
    ok = lerDoisAFDsJson(nome, &a1, &a2);
  } else {
    ok = lerAutomatoOpcao("AFD 1", &a1) && lerAutomatoOpcao("AFD 2", &a2);
  }

  if (!ok) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF)
      ;
    pausarTela();
    return;
  }

  if (!unirAFDs(&a1, &a2, &uniao)) {
    printf("\nNao foi possivel realizar a uniao (limite de estados excedido).\n");
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF)
      ;
    pausarTela();
    return;
  }

  printf("\n--- AFD 1 ---\n");
  imprimirAFD(&a1);
  printf("\n--- AFD 2 ---\n");
  imprimirAFD(&a2);
  printf("\n--- AFD Uniao (L(M1) U L(M2)) ---\n");
  imprimirAFD(&uniao);

  int tem_min = minimizarAFD(&uniao, &min);
  if (tem_min) {
    printf("\n--- AFD Uniao Minimizado ---\n");
    imprimirAFD(&min);
  }

  int op_exp = 0;
  do {
    printf("\nDeseja exportar algum automato desta operacao?\n");
    printf("1 - Exportar AFD 1 (.txt / .json)\n");
    printf("2 - Exportar AFD 2 (.txt / .json)\n");
    printf("3 - Exportar AFD Uniao (resultado) (.txt / .json)\n");
    if (tem_min)
      printf("4 - Exportar AFD Uniao Minimizado (.txt / .json)\n");
    printf("0 - Nao exportar / Voltar\n");
    printf("Opcao: ");
    if (scanf("%d", &op_exp) != 1) {
      int ch;
      while ((ch = getchar()) != '\n' && ch != EOF)
        ;
      break;
    }
    if (op_exp == 1)
      oferecerExportacaoAFD(&a1, "afd_1");
    else if (op_exp == 2)
      oferecerExportacaoAFD(&a2, "afd_2");
    else if (op_exp == 3)
      oferecerExportacaoAFD(&uniao, "afd_uniao");
    else if (op_exp == 4 && tem_min)
      oferecerExportacaoAFD(&min, "afd_uniao_minimizado");
  } while (op_exp != 0);

  int ch;
  while ((ch = getchar()) != '\n' && ch != EOF)
    ;
  pausarTela();
}
