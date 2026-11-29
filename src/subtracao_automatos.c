/* ==========================================================================
   subtracao_automatos.c - Subtracao de automatos finitos: L(M1) - L(M2)

   IDEIA GERAL
   -----------
   Uma palavra w pertence a L(M1) - L(M2) quando M1 aceita w E M2 rejeita w.
   Para decidir isso, roda-se M1 e M2 "em paralelo" sobre a mesma palavra:
   o estado do automato resultante e um PAR (p, q), onde p e o estado em que
   M1 esta e q e o estado em que M2 esta. Isso e o PRODUTO CARTESIANO.
   O par (p, q) e de aceitacao se  p in F1  E  q NAO in F2.

   Detalhe que obriga a DETERMINIZAR antes: "q nao e final" so significa
   "M2 rejeita w" se M2 tiver um unico caminho para w (AFD). Num AFN, um
   estado q nao final pode conviver com outro caminho que aceita; trocar
   "final" por "nao final" nao inverte a linguagem. Por isso o programa:

     AF qualquer --(1) subconjuntos--> AFD --(2) produto--> AFD da subtracao
                                                  --(3) Moore--> AFD minimo

   (1) Construcao de subconjuntos, com fecho-lambda e VARIOS estados iniciais
       (o inicial do AFD e o conjunto de todos os iniciais, ja com o fecho).
   (2) Produto cartesiano por busca em largura (BFS), gerando so os pares
       alcancaveis a partir do par inicial. Transicao ausente leva a um POCO
       (estado morto) implicito, que nunca e final.
   (3) Minimizacao de Moore, feita em minimizar_afd.c (so e chamada no menu).

   ORGANIZACAO DO ARQUIVO
   ----------------------
   Parte 1 - subtrairAFDs: o nucleo (produto cartesiano).
   Parte 2 - AF generico: validacao, fecho-lambda, subconjuntos, subtrairAFNs.
   Parte 3 - Leitura estrita de AF por teclado, .txt e .json.
   Parte 4 - Menu da opcao 8.

   LIMITES: AF de entrada com ate 64 estados (cabem numa mascara uint64_t);
   AFD determinizado e AFD resultado com ate MAX_ESTADOS (100) estados;
   alfabeto unificado com ate MAX_SIMBOLOS (26) simbolos. O pior caso da
   determinizacao e exponencial (2^n), mas so os subconjuntos ALCANCAVEIS sao
   gerados e o total e limitado a MAX_ESTADOS.
   ========================================================================== */

#include "subtracao_automatos.h"
#include "commons.h"
#include "exportar_automato.h"
#include "json_reader.h"
#include "minimizar_afd.h"
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ==========================================================================
   Parte 1 - Subtracao de AFDs (produto cartesiano)
   ========================================================================== */

/* --------------------------------------------------------------------------
   proximoEstado: um passo do AFD 'a' a partir do estado 'p' lendo o simbolo 'c'.

   Retorna o destino, ou a->n quando nao ha destino. O indice a->n e um
   estado MORTO VIRTUAL: nao existe nas matrizes do AFD, so e usado aqui como
   "codigo" para "preso para sempre" (nunca final, e todo passo a partir dele
   continua nele).

   Casos que levam ao morto:
   - p ja e o morto (p fora de 0..n-1, em particular p == a->n);
   - o simbolo 'c' nao existe no alfabeto de 'a' (acontece quando o alfabeto
     unificado tem simbolos que so o outro automato conhece);
   - a transicao delta[p][s] e -1 (AFD parcial).

   O simbolo e procurado pelo VALOR (a->alfabeto[s] == c), nao pela posicao
   da coluna: os dois AFDs podem listar o alfabeto em ordens diferentes.
   -------------------------------------------------------------------------- */
static int proximoEstado(const AFD *a, int p, char c) {
  if (p < 0 || p >= a->n)
    return a->n; /* Estado morto */

  for (int s = 0; s < a->m; s++) {
    if (a->alfabeto[s] == c) {
      int d = a->delta[p][s];
      return (d >= 0 && d < a->n) ? d : a->n;
    }
  }
  return a->n; /* Simbolo nao presente ou transicao indefinida */
}

/* --------------------------------------------------------------------------
   subtrairAFDs: calcula o AFD que reconhece L(a1) - L(a2).

   Como funciona (passos):
   0) Valida a1 e a2 (validarAFD). Sem isso, um estado inicial ou destino fora
      do intervalo faria o codigo acessar 'mapa' e os vetores fora dos limites.
   1) Monta o alfabeto unificado (uniao dos dois). Os simbolos de a1 vem
      primeiro, depois os novos de a2. Se passar de MAX_SIMBOLOS, falha.
   2) BFS sobre pares (p, q), a partir de (inicial1, inicial2):
        - 'mapa[p][q]' guarda o numero do estado do resultado que representa o
          par (ou -1 se o par ainda nao foi visto). Tem uma linha/coluna extra
          para o morto virtual (indice a->n).
        - 'qp[]' e 'qq[]' guardam, por numero de estado do resultado, o par
          (p, q) correspondente. Eles funcionam tambem como a FILA da BFS:
          'ini' aponta o proximo a processar e 'fim' onde entra o proximo novo.
        - Para cada par retirado da fila: define se e final (p final E q nao
          final) e, para cada simbolo do alfabeto unificado, calcula o par
          destino. Se o destino e novo, ganha numero e entra na fila.
      So pares ALCANCAVEIS sao criados (o produto completo teria n1*n2 pares).
   3) O resultado fica em 'r' (local) e so e copiado para *saida no final.
      Assim: em erro 'saida' fica intacta, e saida pode ser a1 ou a2 (as
      entradas so sao lidas antes da copia final).

   Particularidades:
   - O resultado e sempre COMPLETO (todo delta[u][s] definido), pois o morto
     vira um par comum, como (p, a2->n).
   - Par com a1 morto, (a1->n, q), nunca e final e so volta para pares com
     a1 morto: e um poco. Varios pares assim podem existir (um por q); a
     minimizacao os junta depois.
   - Retorna 0 se o resultado passar de MAX_ESTADOS estados.
   - 'mapa' e static (~40 KB) para nao pesar na pilha. Por isso a funcao nao e
     reentrante; nao ha problema, o programa e de uma thread so.
   -------------------------------------------------------------------------- */
int subtrairAFDs(const AFD *a1, const AFD *a2, AFD *saida) {
  /* Valida as duas entradas: sem isso, um inicial/estado fora do intervalo
     acessaria 'mapa' e os vetores fora dos limites. */
  if (!saida || validarAFD(a1) != NULL || validarAFD(a2) != NULL)
    return 0;

  /* 1) Alfabeto unificado */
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

  /* 2) Mapeamento de pares (p, q) para id de estado no AFD resultante.
        O resultado e montado em 'r' e so copiado para *saida no sucesso:
        assim 'saida' fica intacta em erro e pode ser a1 ou a2. */
  static int mapa[MAX_ESTADOS + 1][MAX_ESTADOS + 1];
  for (int i = 0; i <= a1->n; i++) {
    for (int j = 0; j <= a2->n; j++) {
      mapa[i][j] = -1;
    }
  }

  int qp[MAX_ESTADOS], qq[MAX_ESTADOS];
  int ini = 0, fim = 0;

  /* Resultado parcial: tudo zerado, todas as transicoes comecam em -1. */
  AFD r;
  memset(&r, 0, sizeof r);
  r.n = 0;
  r.m = m;
  r.inicial = 0;
  for (int s = 0; s < m; s++)
    r.alfabeto[s] = alf[s];
  for (int i = 0; i < MAX_ESTADOS; i++)
    for (int s = 0; s < MAX_SIMBOLOS; s++)
      r.delta[i][s] = -1;

  /* Estado inicial do produto (q0_1, q0_2) */
  mapa[a1->inicial][a2->inicial] = r.n++;
  qp[fim] = a1->inicial;
  qq[fim] = a2->inicial;
  fim++;

  /* 3) BFS: constroi apenas os pares alcancaveis */
  while (ini < fim) {
    int u = ini++;
    int p = qp[u], q = qq[u];

    /* Subtracao: aceita se p in F1 E q NAO in F2.
       O estado morto de a2 (q == a2->n) nao e final, entao conta como "nao in
       F2". */
    int f1 = (p < a1->n && a1->final[p]);
    int f2 = (q < a2->n && a2->final[q]);
    r.final[u] = (f1 && !f2) ? 1 : 0;

    for (int s = 0; s < m; s++) {
      int np = proximoEstado(a1, p, alf[s]);
      int nq = proximoEstado(a2, q, alf[s]);

      if (mapa[np][nq] == -1) {
        if (r.n >= MAX_ESTADOS)
          return 0;
        int id = r.n++;
        mapa[np][nq] = id;
        qp[fim] = np;
        qq[fim] = nq;
        fim++;
      }
      r.delta[u][s] = mapa[np][nq];
    }
  }

  *saida = r;
  return 1;
}

/* ==========================================================================
   Parte 2 - AF generico (varios estados iniciais + transicoes lambda)

   Aqui um AF e representado por AFNMultiplo (afn_multiplos_estados.h): os
   conjuntos de estados sao MASCARAS DE BITS de 64 bits (bit i ligado = estado
   qi no conjunto). Assim "uniao de conjuntos" e um simples OR, e "q esta no
   conjunto" e um AND com BIT(q).
   ========================================================================== */

/* Mascara com so o bit i ligado. O 'UINT64_C(1)' (e nao 1) garante 64 bits:
   deslocar um 'int' de 32 bits por 40, por exemplo, seria comportamento
   indefinido. */
#define BIT(i) (UINT64_C(1) << (i))

/* --------------------------------------------------------------------------
   validarAFNMultiplo: confere se o AF e consistente. Retorna NULL se ok ou a
   mensagem do primeiro problema encontrado.

   Por que validar: o resto do codigo usa 'a->n' como limite de lacos e as
   mascaras como conjuntos. Bits ligados alem de n-1, alfabeto repetido ou
   falta de estado inicial produziriam resultados errados em silencio.

   Verificacoes, em ordem:
   - n em 1..64 e m em 1..26;
   - alfabeto com simbolos visiveis (isgraph) e sem repeticao;
   - pelo menos 1 estado inicial (iniciais_mask != 0);
   - nenhum bit de inicial/final/transicao fora de 0..n-1 ('perm' e a
     mascara dos bits validos; com n == 64 sao todos, pois BIT(64) seria
     indefinido);
   - vetores inicial[]/final[] valem 0 ou 1 e COINCIDEM com as mascaras (as
     duas representacoes descrevem os mesmos conjuntos).
   -------------------------------------------------------------------------- */
const char *validarAFNMultiplo(const AFNMultiplo *a) {
  if (!a)
    return "AF nulo.";
  if (a->n < 1 || a->n > MAX_AFN_ME_ESTADOS)
    return "Quantidade de estados invalida (1 a 64).";
  if (a->m < 1 || a->m > MAX_SIMBOLOS)
    return "Tamanho de alfabeto invalido (1 a 26).";
  for (int s = 0; s < a->m; s++) {
    if (!isgraph((unsigned char)a->alfabeto[s]))
      return "Alfabeto com simbolo invalido (use caracteres visiveis).";
    for (int t = 0; t < s; t++)
      if (a->alfabeto[s] == a->alfabeto[t])
        return "Alfabeto com simbolo repetido.";
  }
  /* Com 64 estados todos os bits sao validos (deslocar por 64 seria UB). */
  uint64_t perm = a->n == 64 ? UINT64_MAX : (BIT(a->n) - 1);
  if (a->iniciais_mask == 0)
    return "O AF precisa de pelo menos 1 estado inicial.";
  if ((a->iniciais_mask & ~perm) || (a->finais_mask & ~perm))
    return "Estado inicial ou final fora do intervalo.";

  uint64_t ini = 0, fin = 0;
  for (int p = 0; p < a->n; p++) {
    if ((a->inicial[p] != 0 && a->inicial[p] != 1) ||
        (a->final[p] != 0 && a->final[p] != 1))
      return "Marcacao de estado inicial/final invalida.";
    if (a->inicial[p])
      ini |= BIT(p);
    if (a->final[p])
      fin |= BIT(p);
    if (a->trans_lambda[p] & ~perm)
      return "Transicao lambda para estado fora do intervalo.";
    for (int s = 0; s < a->m; s++)
      if (a->trans[p][s] & ~perm)
        return "Transicao para estado fora do intervalo.";
  }
  if (ini != a->iniciais_mask || fin != a->finais_mask)
    return "Estados iniciais/finais inconsistentes.";
  return NULL;
}

/* --------------------------------------------------------------------------
   fechoLambda: devolve o FECHO-LAMBDA de um conjunto de estados, isto e, o
   conjunto de todos os estados alcancaveis a partir dele usando so
   transicoes lambda (zero ou mais). O proprio conjunto esta incluido.

   Como funciona: ponto fixo. Parte de r = conj e repete: para cada estado q
   ja em r, junta em r os destinos lambda de q ainda nao presentes. Para
   quando uma volta completa nao acrescenta nada. Termina porque r so cresce
   e tem no maximo 64 bits.

   'novos = trans_lambda[q] & ~r' sao so os destinos ainda ausentes; o teste
   'if (novos)' e o que indica que houve mudanca.
   -------------------------------------------------------------------------- */
static uint64_t fechoLambda(const AFNMultiplo *a, uint64_t conj) {
  uint64_t r = conj;
  int mudou = 1;
  while (mudou) {
    mudou = 0;
    for (int q = 0; q < a->n; q++) {
      if (r & BIT(q)) {
        uint64_t novos = a->trans_lambda[q] & ~r;
        if (novos) {
          r |= novos;
          mudou = 1;
        }
      }
    }
  }
  return r;
}

/* --------------------------------------------------------------------------
   determinizarAFNMultiplo: CONSTRUCAO DE SUBCONJUNTOS. Transforma o AF num
   AFD equivalente (mesma linguagem).

   Ideia: cada estado do AFD representa um CONJUNTO de estados do AF em que
   ele poderia estar depois de ler o que foi lido ate aqui. Regras:
   - Estado inicial do AFD = fecho-lambda do conjunto de TODOS os estados
     iniciais. (E aqui que os varios iniciais entram: o AF "comeca em todos
     ao mesmo tempo", e o fecho-lambda inclui o que se alcanca sem ler nada.)
   - Transicao: delta(S, x) = fecho-lambda( uniao de trans[q][x] para q em S ).
     Primeiro "move-se" com o simbolo x a partir de cada q de S, depois
     aplica-se o fecho-lambda.
   - S e final se contem ALGUM estado final do AF (basta um caminho aceitar).

   Como funciona: BFS. 'conj[u]' e o subconjunto que o estado u representa; o
   vetor tambem e a fila. Para cada estado u e cada simbolo s calcula o
   subconjunto destino 'mov'; se ele ja existe em conj[] reaproveita o
   numero, senao cria um estado novo (limitado a MAX_ESTADOS).

   Particularidades:
   - Subconjunto vazio NAO vira estado: a transicao fica -1 (poco implicito).
     O AFD resultante e, portanto, PARCIAL; subtrairAFDs sabe lidar com isso.
   - So subconjuntos alcancaveis sao criados, entao quase sempre ha bem menos
     que 2^n estados.
   - Em AFD ja deterministico o resultado e uma copia equivalente, so com
     os estados renumerados pela ordem da BFS.
   - Em erro (entrada invalida ou mais de MAX_ESTADOS subconjuntos), retorna 0
     sem tocar em 'saida' (o AFD e montado em 'r' e copiado so no final).
   -------------------------------------------------------------------------- */
int determinizarAFNMultiplo(const AFNMultiplo *a, AFD *saida) {
  if (!saida || validarAFNMultiplo(a) != NULL)
    return 0;

  AFD r;
  memset(&r, 0, sizeof r);
  r.m = a->m;
  for (int s = 0; s < a->m; s++)
    r.alfabeto[s] = a->alfabeto[s];
  for (int i = 0; i < MAX_ESTADOS; i++)
    for (int s = 0; s < MAX_SIMBOLOS; s++)
      r.delta[i][s] = -1;

  uint64_t conj[MAX_ESTADOS];
  int n = 0;
  conj[n++] = fechoLambda(a, a->iniciais_mask);
  r.inicial = 0;

  for (int u = 0; u < n; u++) {
    r.final[u] = (conj[u] & a->finais_mask) != 0;
    for (int s = 0; s < a->m; s++) {
      uint64_t mov = 0;
      for (int q = 0; q < a->n; q++)
        if (conj[u] & BIT(q))
          mov |= a->trans[q][s];
      mov = fechoLambda(a, mov);
      if (mov == 0)
        continue; /* poco implicito */

      int v = 0;
      while (v < n && conj[v] != mov)
        v++;
      if (v == n) {
        if (n >= MAX_ESTADOS)
          return 0;
        conj[n++] = mov;
      }
      r.delta[u][s] = v;
    }
  }
  r.n = n;
  *saida = r;
  return 1;
}

/* --------------------------------------------------------------------------
   subtrairAFNs: subtracao de dois AFs quaisquer. Determiniza cada um e entrega
   os dois AFDs a subtrairAFDs. A cadeia de && para na primeira falha (entrada
   invalida, mais de MAX_ESTADOS subconjuntos ou produto grande demais) e
   retorna 0; so no sucesso total retorna 1. Em erro 'saida' fica intacta,
   pois so subtrairAFDs escreve nela e ja garante isso.
   -------------------------------------------------------------------------- */
int subtrairAFNs(const AFNMultiplo *a1, const AFNMultiplo *a2, AFD *saida) {
  AFD d1, d2;
  if (!saida)
    return 0;
  return determinizarAFNMultiplo(a1, &d1) && determinizarAFNMultiplo(a2, &d2) &&
         subtrairAFDs(&d1, &d2, saida);
}

/* ==========================================================================
   Parte 3 - Leitura (teclado, .txt, .json) de AF generico

   Todas as leituras sao ESTRITAS: qualquer problema rejeita o automato inteiro
   com uma mensagem (em vez de ignorar a linha ruim e calcular com um AF
   diferente do que o usuario escreveu). Cada leitor monta o AF numa variavel
   local e so o copia para o chamador quando tudo esta valido.
   ========================================================================== */

/* Descarta o que sobrou da linha atual da entrada padrao (ate o '\n' ou EOF).
   Usada depois de scanf, que deixa o '\n' no buffer. */
static void descartarLinha(void) {
  int c;
  while ((c = getchar()) != '\n' && c != EOF) {
  }
}

/* Le uma linha do teclado sem o '\n' final. Retorna 0 em EOF. Se a linha for
   maior que o buffer, descarta o resto dela (para nao "vazar" para a proxima
   leitura). */
static int lerLinhaStdin(char *buf, size_t tam) {
  if (!fgets(buf, (int)tam, stdin))
    return 0;
  if (!strchr(buf, '\n'))
    descartarLinha(); /* linha maior que o buffer: descarta o resto */
  buf[strcspn(buf, "\r\n")] = '\0';
  return 1;
}

/* Limpa um caminho digitado: tira espacos nas pontas e aspas simples/duplas em
   volta (comum ao arrastar um arquivo para o terminal). Altera o buffer e
   devolve um ponteiro para dentro dele. */
static char *limparCaminho(char *s) {
  while (isspace((unsigned char)*s))
    s++;
  size_t n = strlen(s);
  while (n && isspace((unsigned char)s[n - 1]))
    s[--n] = '\0';
  if (n >= 2 && ((s[0] == '"' && s[n - 1] == '"') ||
                 (s[0] == '\'' && s[n - 1] == '\''))) {
    s[n - 1] = '\0';
    s++;
  }
  return s;
}

/* Converte um token em inteiro de 0 a 'max'. Usa strtol e exige que o token
   inteiro seja numero (sem lixo no fim, como "12abc"), sem overflow e dentro
   da faixa. Retorna 1 e grava em *v se ok; 0 caso contrario. */
static int paraInt(const char *s, int max, int *v) {
  char *fim;
  if (!s || !*s)
    return 0;
  errno = 0;
  long n = strtol(s, &fim, 10);
  if (errno || *fim || n < 0 || n > max)
    return 0;
  *v = (int)n;
  return 1;
}

/* Preenche os vetores inicial[]/final[] e as contagens qtd_iniciais/qtd_finais
   a partir das MASCARAS. Os leitores so mexem nas mascaras durante a leitura
   e chamam esta funcao no fim, garantindo que as duas representacoes batam
   (condicao que validarAFNMultiplo exige). */
static void finalizarMascaras(AFNMultiplo *a) {
  a->qtd_iniciais = 0;
  a->qtd_finais = 0;
  for (int i = 0; i < a->n; i++) {
    a->inicial[i] = (a->iniciais_mask & BIT(i)) != 0;
    a->final[i] = (a->finais_mask & BIT(i)) != 0;
    a->qtd_iniciais += a->inicial[i];
    a->qtd_finais += a->final[i];
  }
}

/* --------------------------------------------------------------------------
   lerAFTxt: leitura ESTRITA de um .txt. Formato (serve para AFD, AFN e
   AFN-lambda):

     <n> <m>                                   estados (1..64) e simbolos (1..26)
     <simbolo_1> ... <simbolo_m>               alfabeto
     <inicial>   ou   <qtd> <i1> <i2> ...      um inicial, ou varios iniciais
     <qtd_finais> <f1> <f2> ...                finais (qtd 0 = nenhum)
     <origem> <simbolo> <destino> [<destino>...]   uma transicao por linha
                                               ('l' = lambda; '-' = nenhum destino)

   Comentarios (linhas com # ou //) e linhas vazias sao ignorados. Separadores:
   espaco, tab e virgula.

   Como funciona: le linha a linha, quebra em tokens (strtok) e usa 'etapa'
   como uma maquina de estados simples: 0 = cabecalho, 1 = alfabeto,
   2 = iniciais, 3 = finais, 4 em diante = transicoes. 'etapa' so avanca
   quando a linha foi aceita. O automato vai sendo montado em 'r' (local).

   Detalhes de cada etapa:
   - Iniciais: 1 token = o proprio estado inicial; 2 ou mais tokens = o
     primeiro e a quantidade e o numero de tokens tem de ser qtd+1.
   - Transicao: o simbolo e procurado no alfabeto; se nao estiver e for 'l'
     ou 'L', e lambda; se nao for nenhum dos dois, erro. (Se 'l' fizer parte
     do alfabeto, vale como simbolo comum.) Varios destinos na mesma linha sao
     permitidos (nao-determinismo): cada um liga um bit.
   - Toda mensagem de erro informa o numero da linha.

   Fim: exige ter passado das 4 linhas de cabecalho (etapa >= 4), preenche os
   vetores via finalizarMascaras e roda validarAFNMultiplo. Retorna 1 e copia
   para *a so no sucesso; em erro grava a mensagem em 'msg' e retorna 0.
   -------------------------------------------------------------------------- */
static int lerAFTxt(const char *nome, AFNMultiplo *a, char *msg, size_t tam) {
  FILE *f = fopen(nome, "r");
  if (!f) {
    snprintf(msg, tam, "Nao foi possivel abrir '%s'.", nome);
    return 0;
  }
  AFNMultiplo r;
  memset(&r, 0, sizeof r);
  char linha[2048], *tk[160];
  int etapa = 0, nlin = 0, ok = 1;

  while (ok && fgets(linha, sizeof linha, f)) {
    nlin++;
    if (!strchr(linha, '\n') && !feof(f)) {
      snprintf(msg, tam, "Linha %d: muito longa.", nlin);
      ok = 0;
      break;
    }
    char *p = linha;
    while (isspace((unsigned char)*p))
      p++;
    if (!*p || *p == '#' || (p[0] == '/' && p[1] == '/'))
      continue;
    int nt = 0;
    for (char *t = strtok(p, " \t\r\n,"); t; t = strtok(NULL, " \t\r\n,")) {
      if (nt == 160) {
        snprintf(msg, tam, "Linha %d: tokens demais.", nlin);
        ok = 0;
        break;
      }
      tk[nt++] = t;
    }
    if (!ok)
      break;
    if (nt == 0)
      continue;

    if (etapa == 0) {
      if (!(nt == 2 && paraInt(tk[0], MAX_AFN_ME_ESTADOS, &r.n) && r.n > 0 &&
            paraInt(tk[1], MAX_SIMBOLOS, &r.m) && r.m > 0)) {
        snprintf(msg, tam,
                 "Linha %d: cabecalho invalido (use '<estados 1..64> "
                 "<simbolos 1..26>').",
                 nlin);
        ok = 0;
      }
    } else if (etapa == 1) {
      if (nt != r.m) {
        snprintf(msg, tam, "Linha %d: esperados %d simbolos no alfabeto.", nlin,
                 r.m);
        ok = 0;
      }
      for (int s = 0; ok && s < nt; s++) {
        if (strlen(tk[s]) != 1) {
          snprintf(msg, tam, "Linha %d: simbolo '%s' deve ter 1 caractere.",
                   nlin, tk[s]);
          ok = 0;
        } else
          r.alfabeto[s] = tk[s][0];
      }
    } else if (etapa == 2) {
      int q, qtd;
      if (nt == 1) {
        if (paraInt(tk[0], r.n - 1, &q))
          r.iniciais_mask |= BIT(q);
        else
          ok = 0;
      } else {
        if (!(paraInt(tk[0], r.n, &qtd) && qtd >= 1 && nt == qtd + 1))
          ok = 0;
        for (int i = 1; ok && i < nt; i++) {
          if (paraInt(tk[i], r.n - 1, &q))
            r.iniciais_mask |= BIT(q);
          else
            ok = 0;
        }
      }
      if (!ok)
        snprintf(msg, tam,
                 "Linha %d: estados iniciais invalidos (use '<inicial>' ou "
                 "'<qtd> <i1> <i2> ...', estados 0..%d).",
                 nlin, r.n - 1);
    } else if (etapa == 3) {
      int q, qtd;
      if (!(paraInt(tk[0], r.n, &qtd) && nt == qtd + 1))
        ok = 0;
      for (int i = 1; ok && i < nt; i++) {
        if (paraInt(tk[i], r.n - 1, &q))
          r.finais_mask |= BIT(q);
        else
          ok = 0;
      }
      if (!ok)
        snprintf(msg, tam,
                 "Linha %d: estados finais invalidos (use '<qtd> <f1> ...', "
                 "estados 0..%d).",
                 nlin, r.n - 1);
    } else {
      int o, s = -1, lambda = 0;
      if (!(nt >= 3 && paraInt(tk[0], r.n - 1, &o) && strlen(tk[1]) == 1)) {
        snprintf(msg, tam,
                 "Linha %d: transicao mal formatada (use 'origem simbolo "
                 "destino', estados 0..%d).",
                 nlin, r.n - 1);
        ok = 0;
      } else {
        for (int k = 0; k < r.m; k++)
          if (r.alfabeto[k] == tk[1][0])
            s = k;
        lambda = (s < 0 && (tk[1][0] == 'l' || tk[1][0] == 'L'));
        if (s < 0 && !lambda) {
          snprintf(msg, tam, "Linha %d: simbolo '%c' nao pertence ao alfabeto.",
                   nlin, tk[1][0]);
          ok = 0;
        }
      }
      for (int i = 2; ok && i < nt; i++) {
        int d;
        if (nt == 3 && !strcmp(tk[i], "-"))
          continue;
        if (!paraInt(tk[i], r.n - 1, &d)) {
          snprintf(msg, tam, "Linha %d: destino '%s' invalido (estados 0..%d).",
                   nlin, tk[i], r.n - 1);
          ok = 0;
        } else if (lambda)
          r.trans_lambda[o] |= BIT(d);
        else
          r.trans[o][s] |= BIT(d);
      }
    }
    if (ok)
      etapa++;
  }
  int erro_io = ferror(f);
  fclose(f);
  if (!ok)
    return 0;
  if (erro_io || etapa < 4) {
    snprintf(msg, tam,
             "Arquivo incompleto: faltam cabecalho, alfabeto, iniciais ou "
             "finais.");
    return 0;
  }
  finalizarMascaras(&r);
  const char *e = validarAFNMultiplo(&r);
  if (e) {
    snprintf(msg, tam, "%s", e);
    return 0;
  }
  *a = r;
  return 1;
}

/* --------------------------------------------------------------------------
   jsonParaAF: converte um automato lido do JSON (AutomatoJson, de
   json_reader.h) para AF generico, VALIDANDO tudo. Existe porque a conversao
   pronta do projeto (automatoJsonParaAFNMultiplo) ignora em silencio
   indices fora do intervalo e simbolos desconhecidos, o que numa subtracao
   geraria um resultado diferente do que o arquivo descreve.

   Passos: confere limites (n, m, excedeu), exige >= 1 inicial, converte
   iniciais/finais para mascaras conferindo o intervalo e converte cada
   transicao: simbolo do alfabeto -> trans[][]; senao, se o leitor marcou como
   lambda -> trans_lambda[]; senao erro. Note que o simbolo e procurado ANTES
   de olhar o 'is_lambda': assim, um alfabeto que contenha 'l' trata 'l' como
   simbolo comum. Termina com finalizarMascaras + validarAFNMultiplo.
   Retorna 1 e copia para *a so no sucesso; em erro grava 'msg' e retorna 0.
   -------------------------------------------------------------------------- */
static int jsonParaAF(const AutomatoJson *aj, AFNMultiplo *a, char *msg,
                      size_t tam) {
  if (aj->excedeu) {
    snprintf(msg, tam, "O JSON excede os limites (100 estados, 26 simbolos).");
    return 0;
  }
  if (aj->n < 1 || aj->n > MAX_AFN_ME_ESTADOS) {
    snprintf(msg, tam, "Quantidade de estados invalida (1 a %d).",
             MAX_AFN_ME_ESTADOS);
    return 0;
  }
  if (aj->m < 1 || aj->m > MAX_SIMBOLOS) {
    snprintf(msg, tam, "Tamanho de alfabeto invalido (1 a %d).", MAX_SIMBOLOS);
    return 0;
  }
  if (aj->qtd_iniciais < 1) {
    snprintf(msg, tam,
             "O AF precisa de pelo menos 1 estado inicial (encontrados: 0).");
    return 0;
  }
  AFNMultiplo r;
  memset(&r, 0, sizeof r);
  r.n = aj->n;
  r.m = aj->m;
  memcpy(r.alfabeto, aj->alfabeto, (size_t)aj->m);
  for (int i = 0; i < aj->qtd_iniciais; i++) {
    if (aj->iniciais[i] < 0 || aj->iniciais[i] >= aj->n) {
      snprintf(msg, tam, "Estado inicial fora do intervalo.");
      return 0;
    }
    r.iniciais_mask |= BIT(aj->iniciais[i]);
  }
  for (int i = 0; i < aj->qtd_finais; i++) {
    if (aj->finais[i] < 0 || aj->finais[i] >= aj->n) {
      snprintf(msg, tam, "Estado final fora do intervalo.");
      return 0;
    }
    r.finais_mask |= BIT(aj->finais[i]);
  }
  for (int t = 0; t < aj->qtd_transicoes; t++) {
    int o = aj->transicoes[t].origem, d = aj->transicoes[t].destino;
    char sim = aj->transicoes[t].simbolo;
    if (o < 0 || o >= aj->n || d < 0 || d >= aj->n) {
      snprintf(msg, tam, "Transicao com estado fora do intervalo (q%d -> q%d).",
               o, d);
      return 0;
    }
    int s = -1;
    for (int k = 0; k < r.m; k++)
      if (r.alfabeto[k] == sim && sim != '\0')
        s = k;
    if (s >= 0)
      r.trans[o][s] |= BIT(d);
    else if (aj->transicoes[t].is_lambda)
      r.trans_lambda[o] |= BIT(d);
    else {
      snprintf(msg, tam, "Simbolo da transicao q%d -> q%d nao pertence ao "
                         "alfabeto.", o, d);
      return 0;
    }
  }
  finalizarMascaras(&r);
  const char *e = validarAFNMultiplo(&r);
  if (e) {
    snprintf(msg, tam, "%s", e);
    return 0;
  }
  *a = r;
  return 1;
}

/* --------------------------------------------------------------------------
   lerAFJson: le UM AF de um arquivo .json. Se o arquivo tiver 2 automatos,
   usa o de numero 'numero' (1 ou 2, o mesmo numero do operando M1/M2); se
   tiver 1, usa esse. Avisa qual foi usado. 'r' e static porque a estrutura
   (centenas de KB) e grande demais para a pilha. Retorna 1 se ok; senao 0 e
   a mensagem em 'msg'.
   -------------------------------------------------------------------------- */
static int lerAFJson(const char *caminho, int numero, AFNMultiplo *a,
                     char *msg, size_t tam) {
  static ArquivoJsonAutomatos r;
  if (!lerArquivoJson(caminho, &r)) {
    snprintf(msg, tam, "Nao foi possivel ler o JSON '%s'.", caminho);
    return 0;
  }
  const AutomatoJson *aj = (r.qtd_automatos >= 2 && numero == 2) ? &r.a2 : &r.a1;
  if (r.qtd_automatos >= 2)
    printf("Usando o automato%d do arquivo.\n", numero == 2 ? 2 : 1);
  return jsonParaAF(aj, a, msg, tam);
}

/* --------------------------------------------------------------------------
   lerAFOpcao: pergunta como informar o AF de numero 'numero' (1 = M1,
   2 = M2) e repete ate dar certo ou o usuario cancelar.

   Opcoes: 1 = teclado (usa lerAFNMultiplo, que ja e estrito; depois valida),
   2 = arquivo .txt (se o nome terminar em .json, le como JSON), 3 = arquivo
   .json, 0 = cancelar. Se a leitura falhar, mostra o motivo e VOLTA a
   perguntar (nao derruba a operacao). Retorna 1 com *a pronto, ou 0 se o
   usuario cancelou ou a entrada acabou (EOF).

   Cuidado com a mistura de scanf e fgets: lerAFNMultiplo usa scanf e deixa o
   '\n' no buffer; por isso chama-se descartarLinha() logo depois, para o
   proximo fgets nao ler uma linha vazia.
   -------------------------------------------------------------------------- */
static int lerAFOpcao(int numero, AFNMultiplo *a) {
  char linha[1024], msg[256];
  for (;;) {
    printf("\nAF %d: 1 - Teclado | 2 - Arquivo .txt | 3 - Arquivo .json | "
           "0 - Cancelar\nOpcao: ",
           numero);
    fflush(stdout);
    if (!lerLinhaStdin(linha, sizeof linha))
      return 0;
    int op;
    if (!paraInt(linha, 3, &op)) {
      puts("Escolha 0, 1, 2 ou 3.");
      continue;
    }
    if (op == 0)
      return 0;
    if (op == 1) {
      printf("\n");
      int ok = lerAFNMultiplo(a);
      descartarLinha();
      if (feof(stdin) && !ok)
        return 0;
      const char *e = ok ? validarAFNMultiplo(a) : "Dados invalidos.";
      if (!e)
        return 1;
      printf("%s Tente novamente.\n", e);
      continue;
    }
    printf("Nome do arquivo %s (0 = voltar): ", op == 2 ? ".txt" : ".json");
    fflush(stdout);
    if (!lerLinhaStdin(linha, sizeof linha))
      return 0;
    char *nome = limparCaminho(linha);
    if (!*nome || !strcmp(nome, "0"))
      continue;
    int ok = (op == 3 || strstr(nome, ".json") != NULL)
                 ? lerAFJson(nome, numero, a, msg, sizeof msg)
                 : lerAFTxt(nome, a, msg, sizeof msg);
    if (ok)
      return 1;
    printf("%s\n", msg);
  }
}

/* ==========================================================================
   Parte 4 - Menu
   ========================================================================== */

/* --------------------------------------------------------------------------
   menuSubtracaoAutomatos: ponto de entrada da opcao 8 (chamado pelo main).

   Fluxo:
   1) Carrega M1 e M2: ou os dois de um unico .json (automato1/automato2), ou
      cada um separadamente via lerAFOpcao. Se algo falhar, avisa e volta ao
      menu principal.
   2) Determiniza cada AF (determinizarAFNMultiplo). Falha aqui = passou de
      MAX_ESTADOS subconjuntos.
   3) Calcula o produto (subtrairAFDs). Falha aqui = produto passou de
      MAX_ESTADOS estados ou alfabeto unificado passou de MAX_SIMBOLOS.
      As duas falhas tem mensagens separadas para o usuario saber o que houve.
   4) Mostra as etapas: os AFs lidos, os AFDs equivalentes, o AFD da subtracao
      e, se nao houver estado final, avisa que a linguagem e VAZIA.
   5) Minimiza (Moore, em minimizar_afd.c), mostra e oferece exportar. Se a
      minimizacao falhar, oferece exportar o AFD nao minimizado.

   Entrada: o main leu a opcao com scanf, entao o primeiro passo e descartar o
   resto dessa linha. As leituras do menu usam fgets (lerLinhaStdin); a
   exportacao (oferecerExportacaoAFD) usa scanf, por isso ha um
   descartarLinha() antes do pausarTela().
   -------------------------------------------------------------------------- */
void menuSubtracaoAutomatos(void) {
  AFNMultiplo a1, a2;
  AFD d1, d2, subtracao, min;
  char linha[1024], msg[256];

  descartarLinha(); /* resto da linha lida pelo scanf do menu principal */
  limparTela();
  imprimirCabecalho("SUBTRACAO DE AUTOMATOS (AF: AFD/AFN)");

  printf("Aceita AFD, AFN, varios estados iniciais e transicoes lambda ('l').\n");
  printf("Resultado: L(M1) - L(M2) = palavras de M1 que M2 nao aceita.\n\n");
  printf("Como deseja carregar os automatos para a subtracao?\n");
  printf("1 - Ler ambos de um unico arquivo .json (ex: exemplo_leitura.json)\n");
  printf("2 - Informar AF 1 e AF 2 separadamente (teclado / .txt / .json)\n");
  printf("Opcao [padrao: 1]: ");
  fflush(stdout);
  int modo = 1;
  if (lerLinhaStdin(linha, sizeof linha) && linha[0]) {
    if (!paraInt(linha, 2, &modo) || modo < 1)
      modo = 1;
  }

  int ok = 0;
  if (modo == 1) {
    printf("Nome do arquivo .json (ex: exemplo_leitura.json): ");
    fflush(stdout);
    if (lerLinhaStdin(linha, sizeof linha)) {
      char *nome = limparCaminho(linha);
      static ArquivoJsonAutomatos r;
      if (!*nome) {
        printf("Nenhum arquivo informado.\n");
      } else if (!lerArquivoJson(nome, &r) || r.qtd_automatos < 2) {
        if (r.qtd_automatos < 2)
          printf("O arquivo precisa ter 2 automatos (automato1 e "
                 "automato2).\n");
      } else if (!jsonParaAF(&r.a1, &a1, msg, sizeof msg)) {
        printf("automato1: %s\n", msg);
      } else if (!jsonParaAF(&r.a2, &a2, msg, sizeof msg)) {
        printf("automato2: %s\n", msg);
      } else {
        ok = 1;
      }
    }
  } else {
    ok = lerAFOpcao(1, &a1) && lerAFOpcao(2, &a2);
  }

  if (!ok) {
    printf("\nOperacao cancelada ou entrada invalida. Retornando ao menu.\n");
    pausarTela();
    return;
  }

  if (!determinizarAFNMultiplo(&a1, &d1) ||
      !determinizarAFNMultiplo(&a2, &d2)) {
    printf("\nA determinizacao de um dos automatos excede o limite de %d "
           "estados.\n",
           MAX_ESTADOS);
    pausarTela();
    return;
  }
  if (!subtrairAFDs(&d1, &d2, &subtracao)) {
    printf("\nNao foi possivel realizar a subtracao: o produto excede o limite "
           "de %d estados ou o alfabeto unificado excede %d simbolos.\n",
           MAX_ESTADOS, MAX_SIMBOLOS);
    pausarTela();
    return;
  }

  printf("\n--- AF 1 ---\n");
  imprimirAFNMultiplo(&a1);
  printf("\n--- AF 2 ---\n");
  imprimirAFNMultiplo(&a2);
  printf("\n--- AFD equivalente do AF 1 ---\n");
  imprimirAFD(&d1);
  printf("\n--- AFD equivalente do AF 2 ---\n");
  imprimirAFD(&d2);
  printf("\n--- AFD Subtracao (L(M1) - L(M2)) ---\n");
  imprimirAFD(&subtracao);

  int finais = 0;
  for (int i = 0; i < subtracao.n; i++)
    finais += subtracao.final[i] ? 1 : 0;
  if (!finais)
    printf("\nLinguagem vazia: nenhum estado final alcancavel.\n");

  int tem_min = minimizarAFD(&subtracao, &min);
  if (tem_min) {
    printf("\n--- AFD Subtracao Minimizado ---\n");
    imprimirAFD(&min);
  }

  int op_exp = 0;
  do {
    printf("\nDeseja exportar algum automato desta operacao?\n");
    printf("1 - Exportar AF 1 (.txt / .json)\n");
    printf("2 - Exportar AF 2 (.txt / .json)\n");
    printf("3 - Exportar AFD Subtracao (resultado) (.txt / .json)\n");
    if (tem_min)
      printf("4 - Exportar AFD Subtracao Minimizado (.txt / .json)\n");
    printf("0 - Nao exportar / Voltar\n");
    printf("Opcao: ");
    if (scanf("%d", &op_exp) != 1) {
      break;
    }
    if (op_exp == 1)
      oferecerExportacaoAFNMultiplo(&a1, "af_1");
    else if (op_exp == 2)
      oferecerExportacaoAFNMultiplo(&a2, "af_2");
    else if (op_exp == 3)
      oferecerExportacaoAFD(&subtracao, "afd_subtracao");
    else if (op_exp == 4 && tem_min)
      oferecerExportacaoAFD(&min, "afd_subtracao_minimizado");
  } while (op_exp != 0);

  descartarLinha();
  pausarTela();
}