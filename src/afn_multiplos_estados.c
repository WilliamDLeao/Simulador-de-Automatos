/* ==========================================================================
   afn_multiplos_estados.c - Conversao de AFN com multiplos estados iniciais
   (e opcionalmente multiplos finais) para AFN-lambda com inicial unico.

   COMO FUNCIONA A CONVERSAO
   -------------------------
   Dado um AFN com conjunto de estados iniciais I (|I| >= 1) e finais F:
   1) Mantemos todos os n estados originais (0 .. n-1) e suas transicoes.
   2) Criamos um novo estado inicial unico q_novo_ini (indice n) e adicionamos
      uma transicao vazia (lambda) de q_novo_ini para cada estado q em I.
      Assim, qualquer computacao que comecava em algum q in I passa a poder
      comecar em q_novo_ini consumindo lambda.
   3) Opcionalmente (unificar_finais != 0), criamos um novo estado final unico
      q_novo_fim, ligamos cada estado f in F a q_novo_fim via lambda e
      marcamos apenas q_novo_fim como estado de aceitacao.
   ========================================================================== */

#include "afn_multiplos_estados.h"
#include "commons.h"
#include "exportar_automato.h"
#include "json_reader.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------------------
   obterIndiceSimboloMultiplo: busca o indice de um simbolo no alfabeto do AFN.
   Como funciona: percorre sequencialmente a->alfabeto[0 .. a->m - 1]
   comparando cada caractere com 'c'. Retorna o indice (0 .. m-1) se
   encontrar, ou -1 caso o simbolo nao pertenca ao alfabeto.
   -------------------------------------------------------------------------- */
static int obterIndiceSimboloMultiplo(const AFNMultiplo *a, char c) {
  for (int i = 0; i < a->m; i++) {
    if (a->alfabeto[i] == c)
      return i;
  }
  return -1;
}

/* --------------------------------------------------------------------------
   adicionarTransicaoMultiplo: valida e registra a transicao (o, sim) -> d.
   Como funciona:
   - Confere se origem 'o' e destino 'd' estao no intervalo 0 .. a->n - 1;
   - Se 'sim' for 'l' ou 'L', ativa o bit correspondente a 'd' na mascara de
     transicoes vazias a->trans_lambda[o] (usando deslocamento 1ULL << d);
   - Caso contrario, busca o indice 's' do simbolo em a->alfabeto via
     obterIndiceSimboloMultiplo e ativa o bit 'd' em a->trans[o][s].
   Retorna 1 em sucesso ou 0 se estado/simbolo for invalido.
   -------------------------------------------------------------------------- */
static int adicionarTransicaoMultiplo(AFNMultiplo *a, int o, char sim, int d) {
  if (o < 0 || o >= a->n || d < 0 || d >= a->n) {
    printf("Estado fora do intervalo: %d %c %d (intervalo: 0 a %d)\n", o, sim, d, a->n - 1);
    return 0;
  }

  /* Se o simbolo for lambda ('l' ou 'L') */
  if (sim == SIMBOLO_LAMBDA || sim == 'L') {
    a->trans_lambda[o] |= (1ULL << d);
    return 1;
  }

  int s = obterIndiceSimboloMultiplo(a, sim);
  if (s < 0) {
    printf("Simbolo '%c' nao pertence ao alfabeto.\n", sim);
    return 0;
  }

  a->trans[o][s] |= (1ULL << d);
  return 1;
}

/* --------------------------------------------------------------------------
   inicializarAFNMultiplo: zera todos os campos de uma estrutura AFNMultiplo.
   Como funciona: redefine contadores (n, m, qtd_iniciais, qtd_finais) e
   mascaras (iniciais_mask, finais_mask) para 0, e limpa os vetores inicial[],
   final[], trans_lambda[] e a matriz trans[][] ate MAX_ESTADOS.
   -------------------------------------------------------------------------- */
static void inicializarAFNMultiplo(AFNMultiplo *a) {
  a->n = 0;
  a->m = 0;
  a->qtd_iniciais = 0;
  a->iniciais_mask = 0;
  a->qtd_finais = 0;
  a->finais_mask = 0;
  for (int i = 0; i < MAX_ESTADOS; i++) {
    a->inicial[i] = 0;
    a->final[i] = 0;
    a->trans_lambda[i] = 0;
    for (int j = 0; j < MAX_SIMBOLOS; j++) {
      a->trans[i][j] = 0;
    }
  }
}

/* --------------------------------------------------------------------------
   inicializarAFNLambda: zera todos os campos de uma estrutura AFNLambda.
   Como funciona: redefine n, m, inicial, qtd_finais e finais_mask como 0 e
   limpa final[], trans_lambda[] e trans[][] antes de construir a saida.
   -------------------------------------------------------------------------- */
static void inicializarAFNLambda(AFNLambda *a) {
  a->n = 0;
  a->m = 0;
  a->inicial = 0;
  a->qtd_finais = 0;
  a->finais_mask = 0;
  for (int i = 0; i < MAX_ESTADOS; i++) {
    a->final[i] = 0;
    a->trans_lambda[i] = 0;
    for (int j = 0; j < MAX_SIMBOLOS; j++) {
      a->trans[i][j] = 0;
    }
  }
}

/* --------------------------------------------------------------------------
   lerLinhaUtil: le a proxima linha valida de um arquivo texto.
   Como funciona: le linhas com fgets em loop; remove '\r' e '\n' finais;
   avanca sobre espacos em branco iniciais; descarta linhas vazias ou de
   comentario ('#' ou '//'); e, se havia espacos no inicio, move o conteudo
   para o comeco do buffer com memmove. Retorna 1 se obteve linha, 0 em EOF.
   -------------------------------------------------------------------------- */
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

/* --------------------------------------------------------------------------
   lerAFNMultiplo: realiza a leitura interativa do AFN pelo teclado.
   Como funciona:
   1) Inicializa 'a' e le n (maximo MAX_AFN_ME_ESTADOS - 2, reservando ate 2
      estados extras para novo inicial e novo final) e m;
   2) Le os simbolos do alfabeto, bloqueando 'l'/'L' por serem reservados;
   3) Le qtd_iniciais e cada estado inicial, evitando duplicatas e marcando
      tanto a->inicial[ini] quanto o bit correspondente em a->iniciais_mask;
   4) Le qtd_finais e cada estado final, preenchendo final[] e finais_mask;
   5) Le a quantidade de transicoes e cada tripla 'origem simbolo destino',
      inserindo-as via adicionarTransicaoMultiplo.
   Retorna 1 se toda a leitura for valida, ou 0 em caso de erro.
   -------------------------------------------------------------------------- */
int lerAFNMultiplo(AFNMultiplo *a) {
  inicializarAFNMultiplo(a);

  printf("Quantidade de estados (1 a %d): ", MAX_AFN_ME_ESTADOS - 2);
  if (scanf("%d", &a->n) != 1 || a->n < 1 || a->n > MAX_AFN_ME_ESTADOS - 2) {
    printf("Quantidade de estados invalida.\n");
    return 0;
  }

  printf("Tamanho do alfabeto (1 a %d): ", MAX_SIMBOLOS);
  if (scanf("%d", &a->m) != 1 || a->m < 1 || a->m > MAX_SIMBOLOS) {
    printf("Tamanho de alfabeto invalido.\n");
    return 0;
  }

  printf("Simbolos (separados por espaco, 'l' e reservado para lambda): ");
  for (int s = 0; s < a->m; s++) {
    if (scanf(" %c", &a->alfabeto[s]) != 1) {
      printf("Erro ao ler o alfabeto.\n");
      return 0;
    }
    if (a->alfabeto[s] == SIMBOLO_LAMBDA || a->alfabeto[s] == 'L') {
      printf("O simbolo 'l' e reservado para transicoes lambda.\n");
      return 0;
    }
  }

  printf("Quantidade de estados iniciais (1 a %d): ", a->n);
  if (scanf("%d", &a->qtd_iniciais) != 1 || a->qtd_iniciais < 1 || a->qtd_iniciais > a->n) {
    printf("Quantidade de estados iniciais invalida.\n");
    return 0;
  }

  printf("Informe os %d estados iniciais (numeros de 0 a %d): ", a->qtd_iniciais, a->n - 1);
  for (int i = 0; i < a->qtd_iniciais; i++) {
    int ini;
    if (scanf("%d", &ini) != 1 || ini < 0 || ini >= a->n) {
      printf("Estado inicial invalido: %d\n", ini);
      return 0;
    }
    if (a->inicial[ini]) {
      printf("Estado inicial repetido: q%d\n", ini);
      i--;
      continue;
    }
    a->inicial[ini] = 1;
    a->iniciais_mask |= (1ULL << ini);
  }

  printf("Quantidade de estados finais (0 a %d): ", a->n);
  if (scanf("%d", &a->qtd_finais) != 1 || a->qtd_finais < 0 || a->qtd_finais > a->n) {
    printf("Quantidade de estados finais invalida.\n");
    return 0;
  }

  if (a->qtd_finais > 0) {
    printf("Informe os %d estados finais (numeros de 0 a %d): ", a->qtd_finais, a->n - 1);
    for (int i = 0; i < a->qtd_finais; i++) {
      int fin;
      if (scanf("%d", &fin) != 1 || fin < 0 || fin >= a->n) {
        printf("Estado final invalido: %d\n", fin);
        return 0;
      }
      if (a->final[fin]) {
        printf("Estado final repetido: q%d\n", fin);
        i--;
        continue;
      }
      a->final[fin] = 1;
      a->finais_mask |= (1ULL << fin);
    }
  }

  int qtd;
  printf("Quantidade de transicoes: ");
  if (scanf("%d", &qtd) != 1 || qtd < 0) {
    printf("Quantidade de transicoes invalida.\n");
    return 0;
  }

  if (qtd > 0)
    printf("Digite cada transicao como: origem simbolo destino (ex: 0 a 1 ou 0 l 2)\n");

  for (int t = 0; t < qtd; t++) {
    int o, d;
    char sim;
    printf("Transicao %d: ", t + 1);
    if (scanf("%d %c %d", &o, &sim, &d) != 3 || !adicionarTransicaoMultiplo(a, o, sim, d))
      return 0;
  }

  return 1;
}

/* --------------------------------------------------------------------------
   lerAFNMultiploArquivo: carrega um AFNMultiplo a partir de arquivo .txt ou .json.
   Como funciona:
   - Se o caminho contiver ".json", delega imediatamente para lerAFNMultiploJson;
   - Caso contrario, abre o .txt e usa lerLinhaUtil + strtok para ler:
     1) 'n' e 'm' (ou apenas 'n', inferindo 'm' pela linha do alfabeto);
     2) Simbolos do alfabeto separados por espaco, tab ou virgula;
     3) Estados iniciais: se a linha tiver 1 numero, trata como inicial unico;
        se tiver varios tokens, usa o primeiro como qtd_iniciais e os seguintes
        como os indices dos estados iniciais;
     4) Estados finais no formato '<qtd_finais> <f1> <f2> ...';
     5) Transicoes ate EOF: ignora uma eventual linha inicial com 1 numero
        (quantidade de transicoes) e adiciona cada destino da linha (ignorando
        "-") via adicionarTransicaoMultiplo.
   Retorna 1 em sucesso ou 0 se falhar ao abrir ou validar os cabecalhos.
   -------------------------------------------------------------------------- */
int lerAFNMultiploArquivo(const char *nome, AFNMultiplo *a) {
  if (nome && strstr(nome, ".json") != NULL) {
    return lerAFNMultiploJson(nome, a, 0);
  }
  FILE *f = fopen(nome, "r");
  if (!f) {
    printf("Nao foi possivel abrir o arquivo '%s'.\n", nome);
    return 0;
  }

  inicializarAFNMultiplo(a);
  char buf[512];

  /* 1) Quantidade de estados e tamanho do alfabeto */
  if (!lerLinhaUtil(f, buf, sizeof(buf))) {
    fclose(f);
    return 0;
  }
  int n_val = 0, m_val = 0;
  int lidos = sscanf(buf, "%d %d", &n_val, &m_val);
  if (lidos < 1 || n_val < 1 || n_val > MAX_AFN_ME_ESTADOS - 2) {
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

  /* 3) Estados iniciais: <qtd_iniciais> <i1> <i2> ... (ou se for 1 unico numero no arquivo) */
  if (!lerLinhaUtil(f, buf, sizeof(buf))) {
    fclose(f);
    return 0;
  }

  tok = strtok(buf, " \t,");
  if (!tok) {
    fclose(f);
    return 0;
  }

  int primeiro_num = atoi(tok);
  char *prox_tok = strtok(NULL, " \t,");

  if (!prox_tok) {
    /* Formato antigo com apenas 1 estado inicial direto: ex '0' */
    if (primeiro_num >= 0 && primeiro_num < a->n) {
      a->qtd_iniciais = 1;
      a->inicial[primeiro_num] = 1;
      a->iniciais_mask |= (1ULL << primeiro_num);
    } else {
      fclose(f);
      return 0;
    }
  } else {
    /* Formato <qtd_iniciais> <i1> <i2> ... */
    a->qtd_iniciais = primeiro_num;
    for (int i = 0; i < a->qtd_iniciais && prox_tok; i++) {
      int ini = atoi(prox_tok);
      if (ini >= 0 && ini < a->n) {
        a->inicial[ini] = 1;
        a->iniciais_mask |= (1ULL << ini);
      }
      prox_tok = strtok(NULL, " \t,");
    }
  }

  /* 4) Finais: <qtd_finais> <f1> <f2> ... */
  if (!lerLinhaUtil(f, buf, sizeof(buf))) {
    fclose(f);
    return 0;
  }
  tok = strtok(buf, " \t,");
  if (tok) {
    a->qtd_finais = atoi(tok);
    for (int i = 0; i < a->qtd_finais; i++) {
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

  /* 5) Transicoes ate EOF (suporta linha opcional com quantidade de transicoes) */
  int primeira_linha_trans = 1;
  while (lerLinhaUtil(f, buf, sizeof(buf))) {
    tok = strtok(buf, " \t,");
    if (!tok)
      continue;

    char *segundo = strtok(NULL, " \t,");
    if (primeira_linha_trans && !segundo) {
      /* Se a primeira linha tiver apenas 1 token, e a quantidade de transicoes */
      primeira_linha_trans = 0;
      continue;
    }
    primeira_linha_trans = 0;

    int o = atoi(tok);
    if (!segundo)
      continue;
    char sim = segundo[0];

    while ((tok = strtok(NULL, " \t,")) != NULL) {
      if (strcmp(tok, "-") == 0)
        continue;
      adicionarTransicaoMultiplo(a, o, sim, atoi(tok));
    }
  }

  fclose(f);
  return 1;
}

/* --------------------------------------------------------------------------
   imprimirSubconjuntoBits: formata e imprime um conjunto de estados em bits.
   Como funciona: se mask == 0, imprime "{ }"; senao, percorre e = 0 .. n - 1
   testando (mask & (1ULL << e)) e imprime os estados presentes no formato
   "{q0, q2, ...}".
   -------------------------------------------------------------------------- */
static void imprimirSubconjuntoBits(uint64_t mask, int n) {
  if (mask == 0) {
    printf("{ }");
    return;
  }
  printf("{");
  int prim = 1;
  for (int e = 0; e < n; e++) {
    if (mask & (1ULL << e)) {
      if (!prim)
        printf(", ");
      printf("q%d", e);
      prim = 0;
    }
  }
  printf("}");
}

/* --------------------------------------------------------------------------
   imprimirAFNMultiplo: exibe no terminal o AFN com multiplos estados.
   Como funciona: imprime quantidade de estados, simbolos do alfabeto,
   conjunto de iniciais e finais (usando imprimirSubconjuntoBits) e, para cada
   estado i, lista delta(qi, simbolo) e delta(qi, lambda) se houver transicoes
   vazias partindo de i.
   -------------------------------------------------------------------------- */
void imprimirAFNMultiplo(const AFNMultiplo *a) {
  printf("Quantidade de estados: %d (q0 .. q%d)\n", a->n, a->n - 1);
  printf("Alfabeto            : ");
  for (int s = 0; s < a->m; s++)
    printf("%c ", a->alfabeto[s]);
  printf("\nEstados iniciais    : ");
  imprimirSubconjuntoBits(a->iniciais_mask, a->n);
  printf(" (%d %s)\n", a->qtd_iniciais, a->qtd_iniciais > 1 ? "iniciais" : "inicial");

  printf("Estados finais      : ");
  imprimirSubconjuntoBits(a->finais_mask, a->n);
  printf("\nTransicoes:\n");

  for (int i = 0; i < a->n; i++) {
    for (int s = 0; s < a->m; s++) {
      printf("  delta(q%d, %c) = ", i, a->alfabeto[s]);
      imprimirSubconjuntoBits(a->trans[i][s], a->n);
      printf("\n");
    }
    if (a->trans_lambda[i] != 0) {
      printf("  delta(q%d, lambda) = ", i);
      imprimirSubconjuntoBits(a->trans_lambda[i], a->n);
      printf("\n");
    }
  }
}

/* --------------------------------------------------------------------------
   imprimirAFNLambda: exibe no terminal o AFN-lambda resultante da conversao.
   Como funciona: imprime estados, alfabeto, o estado inicial unico (q<inicial>),
   o conjunto de estados finais e, para cada estado i, todas as transicoes por
   simbolo e as transicoes lambda (inclusive conjuntos vazios "{ }").
   -------------------------------------------------------------------------- */
void imprimirAFNLambda(const AFNLambda *a) {
  printf("Quantidade de estados: %d (q0 .. q%d)\n", a->n, a->n - 1);
  printf("Alfabeto            : ");
  for (int s = 0; s < a->m; s++)
    printf("%c ", a->alfabeto[s]);
  printf("\nEstado inicial unico: q%d\n", a->inicial);
  printf("Estados finais      : ");
  imprimirSubconjuntoBits(a->finais_mask, a->n);
  printf("\nTransicoes:\n");

  for (int i = 0; i < a->n; i++) {
    for (int s = 0; s < a->m; s++) {
      printf("  delta(q%d, %c) = ", i, a->alfabeto[s]);
      imprimirSubconjuntoBits(a->trans[i][s], a->n);
      printf("\n");
    }
    printf("  delta(q%d, lambda) = ", i);
    imprimirSubconjuntoBits(a->trans_lambda[i], a->n);
    printf("\n");
  }
}

/* --------------------------------------------------------------------------
   converterMultiplosParaLambda: transforma AFNMultiplo em AFNLambda equivalente.
   Como funciona:
   - Verifica se entrada->n + 1 (+ 1 se unificar_finais != 0) cabe em MAX_ESTADOS;
   - Inicializa 'saida' e copia n, m, alfabeto, transicoes por simbolo,
     transicoes lambda e estados finais de 'entrada';
   - Aloca o novo estado inicial unico 'novo_ini' (indice saida->n++), marca-o
     como nao-final e adiciona transicoes lambda dele para todos os estados
     com entrada->inicial[i] == 1 (saida->trans_lambda[novo_ini] |= (1ULL << i));
   - Se unificar_finais != 0 e entrada->qtd_finais > 0, aloca 'novo_fim', liga
     cada estado que era final a 'novo_fim' via lambda, remove a marcacao de
     final dos antigos e define apenas 'novo_fim' como estado final.
   Retorna 1 em caso de sucesso, ou 0 se exceder o limite de estados.
   -------------------------------------------------------------------------- */
int converterMultiplosParaLambda(const AFNMultiplo *entrada, AFNLambda *saida, int unificar_finais) {
  int estados_necessarios = entrada->n + 1 + (unificar_finais ? 1 : 0);
  if (estados_necessarios > MAX_ESTADOS) {
    printf("Limite maximo de estados excedido (%d > %d).\n", estados_necessarios, MAX_ESTADOS);
    return 0;
  }

  inicializarAFNLambda(saida);
  saida->n = entrada->n;
  saida->m = entrada->m;
  for (int s = 0; s < entrada->m; s++)
    saida->alfabeto[s] = entrada->alfabeto[s];

  /* 1) Copia todas as transicoes originais por simbolo e lambda */
  for (int i = 0; i < entrada->n; i++) {
    saida->trans_lambda[i] = entrada->trans_lambda[i];
    for (int s = 0; s < entrada->m; s++) {
      saida->trans[i][s] = entrada->trans[i][s];
    }
  }

  /* 2) Copia estados finais */
  saida->qtd_finais = entrada->qtd_finais;
  saida->finais_mask = entrada->finais_mask;
  for (int i = 0; i < entrada->n; i++) {
    saida->final[i] = entrada->final[i];
  }

  /* 3) Cria um NOVO estado inicial unico q_novo_ini */
  int novo_ini = saida->n++;
  saida->inicial = novo_ini;
  saida->final[novo_ini] = 0;
  saida->trans_lambda[novo_ini] = 0;
  for (int s = 0; s < saida->m; s++)
    saida->trans[novo_ini][s] = 0;

  /* Adiciona transicoes lambda do novo inicial para todos os multiplos iniciais originais */
  for (int i = 0; i < entrada->n; i++) {
    if (entrada->inicial[i]) {
      saida->trans_lambda[novo_ini] |= (1ULL << i);
    }
  }

  /* 4) Se solicitado, unifica tambem os multiplos estados finais em um novo unico final */
  if (unificar_finais && entrada->qtd_finais > 0) {
    int novo_fim = saida->n++;
    saida->trans_lambda[novo_fim] = 0;
    for (int s = 0; s < saida->m; s++)
      saida->trans[novo_fim][s] = 0;

    /* Todos os antigos estados finais passam a apontar para o novo_fim via lambda */
    for (int i = 0; i < entrada->n; i++) {
      if (saida->final[i]) {
        saida->trans_lambda[i] |= (1ULL << novo_fim);
        saida->final[i] = 0;
      }
    }
    saida->final[novo_fim] = 1;
    saida->finais_mask = (1ULL << novo_fim);
    saida->qtd_finais = 1;
  }

  return 1;
}

/* --------------------------------------------------------------------------
   salvarAFNLambdaArquivo: exporta um AFNLambda em arquivo .txt para a Opcao 2.
   Como funciona: abre o arquivo para escrita e grava sequencialmente:
   1) 'n m';
   2) simbolos do alfabeto separados por espaco;
   3) estado inicial unico;
   4) '<qtd_finais> <f1> <f2> ...';
   5) numero total de transicoes (contando todos os bits ativos em trans[][] e
      trans_lambda[]);
   6) cada transicao individual no formato '<origem> <simbolo> <destino>',
      usando SIMBOLO_LAMBDA ('l') para as transicoes vazias.
   Retorna 1 em sucesso ou 0 se nao conseguir abrir/criar o arquivo.
   -------------------------------------------------------------------------- */
int salvarAFNLambdaArquivo(const char *nome, const AFNLambda *a) {
  FILE *f = fopen(nome, "w");
  if (!f) {
    printf("Erro ao criar arquivo '%s' para salvar.\n", nome);
    return 0;
  }

  /* 1) Quantidade de estados e tamanho do alfabeto */
  fprintf(f, "%d %d\n", a->n, a->m);

  /* 2) Alfabeto */
  for (int s = 0; s < a->m; s++) {
    fprintf(f, "%c%s", a->alfabeto[s], s == a->m - 1 ? "" : " ");
  }
  fprintf(f, "\n");

  /* 3) Estado inicial unico */
  fprintf(f, "%d\n", a->inicial);

  /* 4) Estados finais */
  fprintf(f, "%d", a->qtd_finais);
  for (int i = 0; i < a->n; i++) {
    if (a->final[i])
      fprintf(f, " %d", i);
  }
  fprintf(f, "\n");

  /* Conta total de transicoes */
  int total_trans = 0;
  for (int i = 0; i < a->n; i++) {
    for (int s = 0; s < a->m; s++) {
      for (int d = 0; d < a->n; d++) {
        if (a->trans[i][s] & (1ULL << d))
          total_trans++;
      }
    }
    for (int d = 0; d < a->n; d++) {
      if (a->trans_lambda[i] & (1ULL << d))
        total_trans++;
    }
  }

  /* 5) Quantidade de transicoes */
  fprintf(f, "%d\n", total_trans);

  /* 6) Transicoes: origem simbolo destino */
  for (int i = 0; i < a->n; i++) {
    for (int s = 0; s < a->m; s++) {
      for (int d = 0; d < a->n; d++) {
        if (a->trans[i][s] & (1ULL << d))
          fprintf(f, "%d %c %d\n", i, a->alfabeto[s], d);
      }
    }
    for (int d = 0; d < a->n; d++) {
      if (a->trans_lambda[i] & (1ULL << d))
        fprintf(f, "%d %c %d\n", i, SIMBOLO_LAMBDA, d);
    }
  }

  fclose(f);
  return 1;
}

/* --------------------------------------------------------------------------
   menuAFNMultiplosParaLambda: submenu interativo da Opcao 1 do menu principal.
   Como funciona:
   1) Exibe o cabecalho e pergunta a origem dos dados (teclado, .txt ou .json),
      chamando lerAFNMultiplo, lerAFNMultiploArquivo ou lerAFNMultiploJson;
   2) Pergunta se deseja unificar apenas os estados iniciais (modo 1) ou
      iniciais e finais (modo 2);
   3) Executa converterMultiplosParaLambda e imprime o AFN original e o
      AFN-lambda resultante;
   4) Opcionalmente solicita um nome de arquivo e salva o resultado com
      salvarAFNLambdaArquivo, limpando o buffer de entrada e pausando ao final.
   -------------------------------------------------------------------------- */
void menuAFNMultiplosParaLambda(void) {
  AFNMultiplo entrada;
  AFNLambda convertida;

  limparTela();
  imprimirCabecalho("CONVERTER AFN COM MULTIPLOS ESTADOS PARA AFN-LAMBDA");

  int opcao, ok;
  char nome[256];

  printf("Como deseja informar o AFN com multiplos estados?\n");
  printf("1 - Digitar pelo teclado\n");
  printf("2 - Ler de arquivo .txt\n");
  printf("3 - Ler de arquivo .json\n");
  printf("Opcao: ");
  if (scanf("%d", &opcao) != 1)
    opcao = 1;

  if (opcao == 2) {
    printf("Nome do arquivo (ex: exemplo_afn_multiplos.txt): ");
    scanf("%255s", nome);
    if (strstr(nome, ".json") != NULL) {
      ok = lerAFNMultiploJson(nome, &entrada, 0);
    } else {
      ok = lerAFNMultiploArquivo(nome, &entrada);
    }
  } else if (opcao == 3) {
    printf("Nome do arquivo .json (ex: exemplo_leitura.json): ");
    scanf("%255s", nome);
    ok = lerAFNMultiploJson(nome, &entrada, 0);
  } else {
    printf("\n");
    ok = lerAFNMultiplo(&entrada);
  }

  if (!ok) {
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF)
      ;
    pausarTela();
    return;
  }

  printf("\nModo de unificacao:\n");
  printf("1 - Unificar apenas estados iniciais (gera novo q_ini -> iniciais via lambda)\n");
  printf("2 - Unificar estados iniciais E estados finais (gera novo q_ini e novo q_fim)\n");
  printf("Opcao: ");
  int modo = 1;
  if (scanf("%d", &modo) != 1)
    modo = 1;

  int unificar_finais = (modo == 2);

  if (!converterMultiplosParaLambda(&entrada, &convertida, unificar_finais)) {
    printf("\nNao foi possivel converter (limite de estados excedido).\n");
    int ch;
    while ((ch = getchar()) != '\n' && ch != EOF)
      ;
    pausarTela();
    return;
  }

  printf("\n--- AFN ORIGINAL COM MULTIPLOS ESTADOS ---\n");
  imprimirAFNMultiplo(&entrada);

  printf("\n--- AFN-LAMBDA RESULTANTE (UNIFICADO) ---\n");
  imprimirAFNLambda(&convertida);

  int op_exp = 0;
  do {
    printf("\nDeseja exportar algum automato desta operacao?\n");
    printf("1 - Exportar AFN original (multiplos estados) (.txt / .json)\n");
    printf("2 - Exportar AFN-lambda resultante (.txt)\n");
    printf("0 - Nao exportar / Voltar\n");
    printf("Opcao: ");
    if (scanf("%d", &op_exp) != 1) {
      int ch;
      while ((ch = getchar()) != '\n' && ch != EOF)
        ;
      break;
    }

    if (op_exp == 1) {
      oferecerExportacaoAFNMultiplo(&entrada, "afn_multiplos_original");
    } else if (op_exp == 2) {
      char nome_salvar[256];
      printf("Nome do arquivo para salvar (ex: afn_lambda_gerado.txt): ");
      if (scanf("%255s", nome_salvar) == 1 &&
          salvarAFNLambdaArquivo(nome_salvar, &convertida)) {
        printf("Arquivo '%s' salvo com sucesso! Compativel com a opcao de conversao AFN-lambda.\n",
               nome_salvar);
      }
    }
  } while (op_exp != 0);

  int ch;
  while ((ch = getchar()) != '\n' && ch != EOF)
    ;
  pausarTela();
}
