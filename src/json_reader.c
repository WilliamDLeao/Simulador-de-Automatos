#include "json_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Lê a próxima string entre aspas duplas a partir de *p, grava em 'out'
   e avança *p para depois da aspa final. Retorna 1 se leu, 0 se chegou ao fim. */
static int ler_str(const char **p, char *out) {
  while (**p && **p != '"')
    (*p)++;
  if (!**p)
    return 0;
  (*p)++;
  while (**p && **p != '"') {
    *out++ = *(*p)++;
  }
  *out = '\0';
  if (**p == '"')
    (*p)++;
  return 1;
}

/* Converte o identificador textual de um estado (ex.: "Q0", "q1" ou "1")
   para o seu índice numérico inteiro. */
static int estado_id(const char *s) {
  return (s[0] == 'Q' || s[0] == 'q') ? atoi(s + 1) : atoi(s);
}

/* Faz o parse de um bloco JSON de autômato ('txt') e preenche 'a' com
   linguagem, alfabeto, estados, iniciais, finais e transições. */
static void parse_secao(const char *txt, AutomatoJson *a) {
  char s[128];
  const char *p;

  p = strstr(txt, "\"linguagem\"");
  if (p) {
    if (ler_str(&p, s)) { /* consome a chave "linguagem" */
      if (ler_str(&p, s)) /* agora le o valor */
        strncpy(a->linguagem, s, sizeof(a->linguagem) - 1);
    }
  }

  p = strstr(txt, "\"alfabeto\"");
  if (p) {
    while (*p && *p != '[')
      p++;
    if (*p == '[')
      p++; /* pula o '[': sem isso uma lista vazia "[]" le a chave seguinte */
    while (*p && *p != ']') {
      if (ler_str(&p, s) && s[0]) {
        if (a->m < JSON_MAX_SIMBOLOS)
          a->alfabeto[a->m++] = s[0];
        else
          a->excedeu = 1;
      }
      while (*p && *p != ',' && *p != ']')
        p++;
      if (*p == ',')
        p++;
    }
  }

  p = strstr(txt, "\"estados\"");
  if (p) {
    while (*p && *p != '[')
      p++;
    if (*p == '[')
      p++; /* pula o '[': sem isso uma lista vazia "[]" le a chave seguinte */
    while (*p && *p != ']') {
      if (ler_str(&p, s)) {
        if (a->n < JSON_MAX_ESTADOS) {
          strncpy(a->nomes_estados[a->n], s, JSON_MAX_NOME_ESTADO - 1);
          a->n++;
        } else
          a->excedeu = 1;
      }
      while (*p && *p != ',' && *p != ']')
        p++;
      if (*p == ',')
        p++;
    }
  }

  p = strstr(txt, "\"estados iniciais\"");
  if (p) {
    while (*p && *p != '[')
      p++;
    if (*p == '[')
      p++; /* pula o '[': sem isso uma lista vazia "[]" le a chave seguinte */
    while (*p && *p != ']') {
      if (ler_str(&p, s)) {
        if (a->qtd_iniciais < JSON_MAX_ESTADOS)
          a->iniciais[a->qtd_iniciais++] = estado_id(s);
        else
          a->excedeu = 1;
      }
      while (*p && *p != ',' && *p != ']')
        p++;
      if (*p == ',')
        p++;
    }
  }

  p = strstr(txt, "\"estados finais\"");
  if (p) {
    while (*p && *p != '[')
      p++;
    if (*p == '[')
      p++; /* pula o '[': sem isso uma lista vazia "[]" le a chave seguinte */
    while (*p && *p != ']') {
      if (ler_str(&p, s)) {
        if (a->qtd_finais < JSON_MAX_ESTADOS)
          a->finais[a->qtd_finais++] = estado_id(s);
        else
          a->excedeu = 1;
      }
      while (*p && *p != ',' && *p != ']')
        p++;
      if (*p == ',')
        p++;
    }
  }

  p = strstr(txt, "\"transi");
  if (p) {
    while (*p && *p != '[')
      p++;
    p++;
    while (*p && *p != ']') {
      while (*p && *p != '[' && *p != ']')
        p++;
      if (*p != '[')
        break;
      p++;
      char o[64] = "", d[64] = "", sim[64] = "";
      ler_str(&p, o);
      ler_str(&p, d);
      ler_str(&p, sim);
      while (*p && *p != ']')
        p++;
      if (*p == ']')
        p++;

      if (a->qtd_transicoes >=
          (int)(sizeof(a->transicoes) / sizeof(a->transicoes[0]))) {
        a->excedeu = 1;
        continue;
      }
      int idx = a->qtd_transicoes++;
      a->transicoes[idx].origem = estado_id(o);
      a->transicoes[idx].destino = estado_id(d);
      a->transicoes[idx].simbolo = sim[0];
      a->transicoes[idx].is_lambda =
          (sim[0] == 'l' || sim[0] == 'L' || !sim[0]);
    }
  }
}

/* Extrai um objeto JSON completo ('{' até o '}' correspondente, respeitando
   aninhamento) a partir de 'inicio'. Retorna string alocada ou NULL. */
static char *extrair_objeto(const char *inicio) {
  const char *p = strchr(inicio, '{');
  if (!p)
    return NULL;
  int depth = 1;
  const char *start = p;
  p++;
  while (*p && depth > 0) {
    if (*p == '{')
      depth++;
    else if (*p == '}')
      depth--;
    p++;
  }
  size_t len = (size_t)(p - start);
  char *bloco = malloc(len + 1);
  if (!bloco)
    return NULL;
  memcpy(bloco, start, len);
  bloco[len] = '\0';
  return bloco;
}

/* Lê o arquivo JSON em 'caminho', localiza "autômato1" e "autômato2" (ou trata
   o arquivo como autômato único) e preenche 'res'. Retorna 1 se ok, 0 se erro. */
int lerArquivoJson(const char *caminho, ArquivoJsonAutomatos *res) {
  memset(res, 0, sizeof(*res));
  FILE *f = fopen(caminho, "rb");
  if (!f) {
    printf("Nao foi possivel abrir '%s'.\n", caminho);
    return 0;
  }
  fseek(f, 0, SEEK_END);
  long tam = ftell(f);
  fseek(f, 0, SEEK_SET);
  if (tam <= 0) {
    fclose(f);
    printf("O arquivo '%s' esta vazio.\n", caminho);
    return 0;
  }

  char *txt = malloc((size_t)tam + 1);
  if (!txt) {
    fclose(f);
    return 0;
  }
  fread(txt, 1, (size_t)tam, f);
  txt[tam] = '\0';
  fclose(f);

  const char *p1 = strstr(txt, "aut\xc3\xb4mato1");
  if (!p1)
    p1 = strstr(txt, "automato1");
  const char *p2 = strstr(txt, "aut\xc3\xb4mato2");
  if (!p2)
    p2 = strstr(txt, "automato2");

  if (p1) {
    char *b1 = extrair_objeto(p1);
    if (b1) {
      strcpy(res->a1.nome, "autômato1");
      parse_secao(b1, &res->a1);
      res->qtd_automatos = 1;
      free(b1);
    }
  }
  if (p2) {
    char *b2 = extrair_objeto(p2);
    if (b2) {
      strcpy(res->a2.nome, "autômato2");
      parse_secao(b2, &res->a2);
      res->qtd_automatos = 2;
      free(b2);
    }
  }
  if (!p1 && !p2) {
    strcpy(res->a1.nome, "autômato1");
    parse_secao(txt, &res->a1);
    res->qtd_automatos = 1;
  }

  free(txt);
  return res->qtd_automatos > 0;
}

/* Converte AutomatoJson para AFD validando limites, alfabeto, inicial único,
   finais e determinismo. Em caso de erro devolve 0 e escreve o motivo em 'msg'. */
static int converterAFD(const AutomatoJson *aj, AFD *afd, char *msg,
                        size_t tam) {
  if (!aj || !afd) {
    snprintf(msg, tam, "Automato inexistente.");
    return 0;
  }
  if (aj->excedeu) {
    snprintf(msg, tam, "O JSON excede os limites (100 estados, 26 simbolos).");
    return 0;
  }
  if (aj->n < 1 || aj->n >= MAX_ESTADOS) {
    snprintf(msg, tam, "Quantidade de estados invalida (1 a %d).",
             MAX_ESTADOS - 1);
    return 0;
  }
  if (aj->m < 1 || aj->m > MAX_SIMBOLOS) {
    snprintf(msg, tam, "Tamanho de alfabeto invalido (1 a %d).", MAX_SIMBOLOS);
    return 0;
  }
  for (int i = 0; i < aj->m; i++)
    for (int j = 0; j < i; j++)
      if (aj->alfabeto[i] == aj->alfabeto[j]) {
        snprintf(msg, tam, "Simbolo '%c' repetido no alfabeto.",
                 aj->alfabeto[i]);
        return 0;
      }
  if (aj->qtd_iniciais != 1) {
    snprintf(msg, tam,
             "Um AFD precisa de exatamente 1 estado inicial (encontrados: %d).",
             aj->qtd_iniciais);
    return 0;
  }
  if (aj->iniciais[0] < 0 || aj->iniciais[0] >= aj->n) {
    snprintf(msg, tam, "Estado inicial fora do intervalo.");
    return 0;
  }
  for (int i = 0; i < aj->qtd_finais; i++)
    if (aj->finais[i] < 0 || aj->finais[i] >= aj->n) {
      snprintf(msg, tam, "Estado final fora do intervalo.");
      return 0;
    }

  afd->n = aj->n;
  afd->m = aj->m;
  memcpy(afd->alfabeto, aj->alfabeto, aj->m);
  afd->inicial = aj->iniciais[0];
  for (int i = 0; i < afd->n; i++) {
    afd->final[i] = 0;
    for (int s = 0; s < afd->m; s++)
      afd->delta[i][s] = -1;
  }
  for (int i = 0; i < aj->qtd_finais; i++)
    afd->final[aj->finais[i]] = 1;

  for (int t = 0; t < aj->qtd_transicoes; t++) {
    int o = aj->transicoes[t].origem, d = aj->transicoes[t].destino;
    char sim = aj->transicoes[t].simbolo;
    int s = -1;
    for (int k = 0; k < afd->m; k++)
      if (afd->alfabeto[k] == sim)
        s = k;
    if (s < 0) {
      if (aj->transicoes[t].is_lambda || (unsigned char)sim >= 0x80)
        snprintf(msg, tam, "Nao e um AFD: ha transicao lambda ou simbolo fora do "
                 "alfabeto (q%d -> q%d).",
                 o, d);
      else
        snprintf(msg, tam, "Simbolo '%c' nao pertence ao alfabeto.", sim);
      return 0;
    }
    if (o < 0 || o >= aj->n || d < 0 || d >= aj->n) {
      snprintf(msg, tam, "Estado fora do intervalo em: %d %c %d", o, sim, d);
      return 0;
    }
    if (afd->delta[o][s] != -1 && afd->delta[o][s] != d) {
      snprintf(msg, tam,
               "Nao e um AFD: q%d com '%c' tem mais de um destino (q%d e q%d).",
               o, sim, afd->delta[o][s], d);
      return 0;
    }
    afd->delta[o][s] = d;
  }
  return 1;
}

/* Converte AutomatoJson para AFD sem expor a mensagem de erro. Retorna 1 se ok. */
int automatoJsonParaAFD(const AutomatoJson *aj, AFD *afd) {
  char msg[160];
  return converterAFD(aj, afd, msg, sizeof(msg));
}

/* Converte AutomatoJson para AFN, preenchendo alfabeto, estado inicial,
   estados finais (vetor e bitmask) e transições por bitmask. */
int automatoJsonParaAFN(const AutomatoJson *aj, AFN *afn) {
  if (!aj || !afn)
    return 0;
  afn->n = aj->n;
  afn->m = aj->m;
  memcpy(afn->alfabeto, aj->alfabeto, aj->m);
  afn->inicial = aj->qtd_iniciais ? aj->iniciais[0] : 0;
  afn->finais_mask = 0;
  for (int i = 0; i < MAX_ESTADOS; i++) {
    afn->final[i] = 0;
    for (int s = 0; s < MAX_SIMBOLOS; s++)
      afn->trans[i][s] = 0;
  }
  for (int i = 0; i < aj->qtd_finais; i++) {
    afn->final[aj->finais[i]] = 1;
    afn->finais_mask |= (1ULL << aj->finais[i]);
  }
  for (int t = 0; t < aj->qtd_transicoes; t++) {
    for (int s = 0; s < afn->m; s++) {
      if (afn->alfabeto[s] == aj->transicoes[t].simbolo) {
        afn->trans[aj->transicoes[t].origem][s] |=
            (1ULL << aj->transicoes[t].destino);
        break;
      }
    }
  }
  return 1;
}

/* Converte AutomatoJson para AFNMultiplo, preservando múltiplos estados
   iniciais, múltiplos finais e transições lambda ('is_lambda'). */
int automatoJsonParaAFNMultiplo(const AutomatoJson *aj, AFNMultiplo *afnm) {
  if (!aj || !afnm)
    return 0;
  afnm->n = aj->n;
  afnm->m = aj->m;
  memcpy(afnm->alfabeto, aj->alfabeto, aj->m);
  afnm->qtd_iniciais = aj->qtd_iniciais ? aj->qtd_iniciais : 1;
  afnm->iniciais_mask = 0;
  afnm->qtd_finais = aj->qtd_finais;
  afnm->finais_mask = 0;
  for (int i = 0; i < MAX_ESTADOS; i++) {
    afnm->inicial[i] = 0;
    afnm->final[i] = 0;
    afnm->trans_lambda[i] = 0;
    for (int s = 0; s < MAX_SIMBOLOS; s++)
      afnm->trans[i][s] = 0;
  }
  for (int i = 0; i < aj->qtd_iniciais; i++) {
    afnm->inicial[aj->iniciais[i]] = 1;
    afnm->iniciais_mask |= (1ULL << aj->iniciais[i]);
  }
  for (int i = 0; i < aj->qtd_finais; i++) {
    afnm->final[aj->finais[i]] = 1;
    afnm->finais_mask |= (1ULL << aj->finais[i]);
  }
  for (int t = 0; t < aj->qtd_transicoes; t++) {
    int o = aj->transicoes[t].origem, d = aj->transicoes[t].destino;
    if (aj->transicoes[t].is_lambda) {
      afnm->trans_lambda[o] |= (1ULL << d);
    } else {
      for (int s = 0; s < afnm->m; s++) {
        if (afnm->alfabeto[s] == aj->transicoes[t].simbolo) {
          afnm->trans[o][s] |= (1ULL << d);
          break;
        }
      }
    }
  }
  return 1;
}

/* Seleciona o autômato 1 ou 2 de 'arq'. Se houver 2 e 'idx' for 0, exibe
   ambos (com a linguagem, se houver) e pergunta ao usuário qual escolher. */
static const AutomatoJson *selecionar(const ArquivoJsonAutomatos *arq,
                                      int idx) {
  if (arq->qtd_automatos <= 1 || idx == 1)
    return &arq->a1;
  if (idx == 2)
    return &arq->a2;
  printf("\nArquivo contem 2 automatos:\n");
  printf("  1 - %s%s%s\n", arq->a1.nome[0] ? arq->a1.nome : "automato1",
         arq->a1.linguagem[0] ? " | Linguagem: " : "",
         arq->a1.linguagem[0] ? arq->a1.linguagem : "");
  printf("  2 - %s%s%s\n", arq->a2.nome[0] ? arq->a2.nome : "automato2",
         arq->a2.linguagem[0] ? " | Linguagem: " : "",
         arq->a2.linguagem[0] ? arq->a2.linguagem : "");
  printf("Escolha (1 ou 2) [1]: ");
  char b[16] = {0};
  if (fgets(b, sizeof(b), stdin) && (b[0] == '\n' || b[0] == '\r'))
    fgets(b, sizeof(b), stdin);
  return (b[0] == '2') ? &arq->a2 : &arq->a1;
}

/* Lê um arquivo JSON e converte o autômato escolhido ('idx') para AFD,
   exibindo a mensagem de erro caso não seja um AFD válido. */
int lerAFDJson(const char *cam, AFD *a, int idx) {
  ArquivoJsonAutomatos r;
  char msg[160];
  if (!lerArquivoJson(cam, &r))
    return 0;
  if (!converterAFD(selecionar(&r, idx), a, msg, sizeof(msg))) {
    printf("%s\n", msg);
    return 0;
  }
  return 1;
}

/* Lê um arquivo JSON e converte o autômato escolhido ('idx') para AFN. */
int lerAFNJson(const char *cam, AFN *a, int idx) {
  ArquivoJsonAutomatos r;
  return lerArquivoJson(cam, &r) &&
         automatoJsonParaAFN(selecionar(&r, idx), a);
}

/* Lê um arquivo JSON e converte o autômato escolhido ('idx') para AFNMultiplo. */
int lerAFNMultiploJson(const char *cam, AFNMultiplo *a, int idx) {
  ArquivoJsonAutomatos r;
  return lerArquivoJson(cam, &r) &&
         automatoJsonParaAFNMultiplo(selecionar(&r, idx), a);
}

/* Lê um arquivo JSON com 2 autômatos (automato1 e automato2) e converte
   ambos para AFD, validando cada um. */
int lerDoisAFDsJson(const char *cam, AFD *a1, AFD *a2) {
  ArquivoJsonAutomatos r;
  if (!lerArquivoJson(cam, &r) || r.qtd_automatos < 2) {
    printf("O arquivo precisa ter 2 automatos (automato1 e automato2).\n");
    return 0;
  }
  char msg[160];
  if (!converterAFD(&r.a1, a1, msg, sizeof(msg))) {
    printf("automato1: %s\n", msg);
    return 0;
  }
  if (!converterAFD(&r.a2, a2, msg, sizeof(msg))) {
    printf("automato2: %s\n", msg);
    return 0;
  }
  return 1;
}

/* Lê um arquivo JSON com 2 autômatos (automato1 e automato2) e converte
   ambos para AFN. */
int lerDoisAFNsJson(const char *cam, AFN *a1, AFN *a2) {
  ArquivoJsonAutomatos r;
  if (!lerArquivoJson(cam, &r) || r.qtd_automatos < 2) {
    printf("O arquivo precisa ter 2 automatos (automato1 e automato2).\n");
    return 0;
  }
  return automatoJsonParaAFN(&r.a1, a1) && automatoJsonParaAFN(&r.a2, a2);
}