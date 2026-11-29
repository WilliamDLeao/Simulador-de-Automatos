#include "interseccao_automatos.h"
#include "complemento_afn.h"
#include "exportar_automato.h"
#include "minimizar_afd.h"
#include "json_reader.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/*
 * Confere quantidades, estado inicial, alfabeto sem repeticoes e destinos do AFD.
 * Aceita -1 como transicao ausente. Retorna 1 se os dados permitem construir o produto.
 */
static int valido(const AFD *a) {
  if (!a || a->n < 1 || a->n > MAX_ESTADOS || a->m < 1 ||
      a->m > MAX_SIMBOLOS || a->inicial < 0 || a->inicial >= a->n)
    return 0;
  for (int s = 0; s < a->m; ++s) {
    for (int t = 0; t < s; ++t)
      if (a->alfabeto[t] == a->alfabeto[s]) return 0;
    for (int p = 0; p < a->n; ++p)
      if (a->delta[p][s] < -1 || a->delta[p][s] >= a->n) return 0;
  }
  return 1;
}

/*
 * Calcula um movimento do AFD procurando c pelo caractere no alfabeto.
 * Retorna -1 se a transicao ou o simbolo faltar. A partir de -1, continua em -1.
 * Esse valor representa um poco implicito que rejeita qualquer continuacao.
 */
static int passo(const AFD *a, int p, char c) {
  if (p < 0) return -1;
  for (int s = 0; s < a->m; ++s)
    if (a->alfabeto[s] == c) return a->delta[p][s];
  return -1;
}

/*
 * Constroi o produto alcancavel dos AFDs, acompanhando os dois com a mesma palavra.
 * Cada estado do resultado guarda um par (p,q) e aceita quando ambos os componentes aceitam.
 * Monta tudo em r e copia para *saida apenas no sucesso. Retorna 0 em dados invalidos ou limite.
 */
int intersectarAFDs(const AFD *a1, const AFD *a2, AFD *saida) {
  AFD r = {0};
  int pares1[MAX_ESTADOS], pares2[MAX_ESTADOS];
  if (!saida || !valido(a1) || !valido(a2)) return 0;
  /* Uniao dos alfabetos; associa simbolos pelo valor, nao pela coluna. */
  for (int i = 0; i < a1->m; ++i) r.alfabeto[r.m++] = a1->alfabeto[i];
  for (int i = 0; i < a2->m; ++i) {
    int s = 0;
    while (s < r.m && r.alfabeto[s] != a2->alfabeto[i]) ++s;
    if (s == r.m) {
      if (r.m == MAX_SIMBOLOS) return 0;
      r.alfabeto[r.m++] = a2->alfabeto[i];
    }
  }
  r.n = 1;
  r.inicial = 0;
  pares1[0] = a1->inicial;
  pares2[0] = a2->inicial;
  /* Busca em largura: o vetor de pares tambem funciona como fila. */
  for (int u = 0; u < r.n; ++u) {
    int p = pares1[u], q = pares2[u];
    /* Um par e final quando os dois chegam a finais apos as mesmas letras.
     * Os testes p/q >= 0 tambem protegem o acesso ao vetor quando ha poco. */
    r.final[u] = p >= 0 && q >= 0 && a1->final[p] && a2->final[q];
    for (int s = 0; s < r.m; ++s) {
      int np = passo(a1, p, r.alfabeto[s]);
      int nq = passo(a2, q, r.alfabeto[s]);
      /* Reutiliza o numero de um par conhecido; pares novos entram no fim da fila. */
      int v = 0;
      while (v < r.n && (pares1[v] != np || pares2[v] != nq)) ++v;
      if (v == r.n) {
        if (r.n == MAX_ESTADOS) return 0;
        pares1[v] = np;
        pares2[v] = nq;
        ++r.n;
      }
      r.delta[u][s] = v;
    }
  }
  /* A atribuicao final entrega um produto completo, inclusive se saida for uma entrada. */
  *saida = r;
  return 1;
}

/*
 * Confere os limites do AFN, os simbolos e as mascaras de bits dos destinos.
 * Tambem compara o vetor final com finais_mask, pois ambos descrevem os mesmos finais.
 * Retorna 1 quando as duas representacoes estao coerentes e os bits apontam para estados existentes.
 */
static int validoAFN(const AFN *a) {
  if (!a || a->n < 1 || a->n > MAX_AFN_ESTADOS || a->m < 1 ||
      a->m > MAX_SIMBOLOS || a->inicial < 0 || a->inicial >= a->n) return 0;
  /* Com 64 estados usamos todos os bits diretamente; deslocar por 64 seria indefinido em C. */
  uint64_t permitidos = a->n == 64 ? UINT64_MAX : (UINT64_C(1) << a->n) - 1;
  uint64_t finais = 0;
  for (int p = 0; p < a->n; ++p) {
    if (a->final[p] != 0 && a->final[p] != 1) return 0;
    if (a->final[p]) finais |= UINT64_C(1) << p;
    for (int s = 0; s < a->m; ++s)
      if (a->trans[p][s] & ~permitidos) return 0;
  }
  if (finais != a->finais_mask) return 0;
  for (int s = 0; s < a->m; ++s) {
    if (!isgraph((unsigned char)a->alfabeto[s])) return 0;
    for (int t = 0; t < s; ++t)
      if (a->alfabeto[s] == a->alfabeto[t]) return 0;
  }
  return 1;
}

/*
 * Oferece a interseccao a outros modulos a partir de dois AFNs sem lambda.
 * Valida, determiniza e completa os dois, entao chama intersectarAFDs.
 * A cadeia de && para na primeira falha e devolve 0; o sucesso devolve 1.
 */
int intersectarAFNs(const AFN *a1, const AFN *a2, AFD *saida) {
  AFD d1, d2;
  if (!saida || !validoAFN(a1) || !validoAFN(a2)) return 0;
  return determinizarAFNCompleto(a1, &d1) &&
         determinizarAFNCompleto(a2, &d2) && intersectarAFDs(&d1, &d2, saida);
}

/*
 * Consome ate ENTER ou EOF no terminal, inclusive a quebra deixada por scanf.
 * Faz a passagem entre leitores baseados em scanf e os menus que usam fgets.
 */
static void descartarLinha(void) {
  int c;
  while ((c = getchar()) != '\n' && c != EOF) {}
}

/*
 * Le uma linha de um arquivo ou do terminal e remove CR/LF ao final.
 * Retorna 1 para linha inteira, 0 para fim de entrada e -1 para linha longa descartada.
 * O chamador decide se pede outra resposta ou rejeita o arquivo.
 */
static int lerLinha(FILE *f, char *buf, int tamanho) {
  if (!fgets(buf, tamanho, f)) return 0;
  if (!strchr(buf, '\n') && !feof(f)) {
    int c;
    while ((c = fgetc(f)) != '\n' && c != EOF) {}
    return -1;
  }
  buf[strcspn(buf, "\r\n")] = 0;
  return 1;
}

/*
 * Converte um token inteiro com strtol e verifica a faixa de zero ate maximo.
 * Exige que a conversao termine no fim do texto e retorna 0 em qualquer erro.
 * Retorna 1 e preenche *valor depois de conferir a entrada.
 */
static int inteiro(const char *s, int maximo, int *valor) {
  char *fim;
  if (!s || !*s) return 0;
  errno = 0;
  long n = strtol(s, &fim, 10);
  if (errno || *fim || n < 0 || n > maximo) return 0;
  *valor = (int)n;
  return 1;
}

/*
 * Le o TXT de AFN por etapas e aceita comentarios em linha propria e varios destinos por seta.
 * O cabecalho informa estados, alfabeto, inicial e finais; as arestas seguem ate EOF.
 * Monta um AFN temporario e entrega em *a apos validar tudo. Retorna 0 ao rejeitar o arquivo.
 */
static int lerArquivo(const char *nome, AFN *a) {
  FILE *f = fopen(nome, "r");
  if (!f) { printf("Nao foi possivel abrir '%s'.\n", nome); return 0; }
  AFN r = {0};
  char linha[2048], *tokens[128];
  int etapa = 0, status, ok = 1;
  while ((status = lerLinha(f, linha, sizeof linha)) != 0) {
    if (status < 0) { ok = 0; break; }
    char *p = linha;
    while (isspace((unsigned char)*p)) ++p;
    if (!*p || *p == '#' || (p[0] == '/' && p[1] == '/')) continue;
    int nt = 0;
    for (char *t = strtok(p, " \t,"); t; t = strtok(NULL, " \t,")) {
      if (nt == 128) { ok = 0; break; }
      tokens[nt++] = t;
    }
    if (!ok || nt == 0) { ok = 0; break; }
    /* Etapas 0..3 correspondem as quatro linhas do cabecalho. */
    if (etapa == 0) {
      ok = nt == 2 && inteiro(tokens[0], MAX_AFN_ESTADOS, &r.n) && r.n > 0 &&
           inteiro(tokens[1], MAX_SIMBOLOS, &r.m) && r.m > 0;
    } else if (etapa == 1) {
      ok = nt == r.m;
      for (int s = 0; ok && s < nt; ++s) {
        ok = strlen(tokens[s]) == 1;
        r.alfabeto[s] = tokens[s][0];
      }
    } else if (etapa == 2) {
      ok = nt == 1 && inteiro(tokens[0], r.n - 1, &r.inicial);
    } else if (etapa == 3) {
      int nf;
      ok = inteiro(tokens[0], r.n, &nf) && nt == nf + 1;
      for (int i = 1; ok && i < nt; ++i) {
        int q;
        ok = inteiro(tokens[i], r.n - 1, &q);
        if (ok) { r.final[q] = 1; r.finais_mask |= UINT64_C(1) << q; }
      }
    } else {
      /* Cada destino liga um bit. O OR preserva os destinos ja lidos para a mesma seta. */
      int origem, s = 0;
      ok = nt >= 3 && inteiro(tokens[0], r.n - 1, &origem) && strlen(tokens[1]) == 1;
      if (ok) {
        while (s < r.m && r.alfabeto[s] != tokens[1][0]) ++s;
        ok = s < r.m;
      }
      for (int i = 2; ok && i < nt; ++i) {
        int destino;
        if (!strcmp(tokens[i], "-") && nt == 3) continue;
        ok = inteiro(tokens[i], r.n - 1, &destino);
        if (ok) r.trans[origem][s] |= UINT64_C(1) << destino;
      }
    }
    if (!ok) break;
    ++etapa;
  }
  if (ferror(f)) ok = 0;
  fclose(f);
  if (!ok || etapa < 4 || !validoAFN(&r)) {
    puts("Arquivo invalido: confira cabecalho, finais e transicoes (sem lambda).");
    return 0;
  }
  *a = r;
  return 1;
}

/*
 * Recebe um dos operandos da interseccao por teclado, TXT ou JSON.
 * O numero identifica M1/M2 nas perguntas e na selecao do objeto do JSON.
 * Repete as tentativas de arquivo/entrada invalida e retorna 0 ao cancelar ou acabar a entrada.
 */
static int lerEntrada(int numero, AFN *a) {
  int opcao;
  char nome[1024];
  for (;;) {
    printf("\nAF %d: 1 - Teclado | 2 - Arquivo (.txt / .json) | 0 - Cancelar\nOpcao: ", numero);
    fflush(stdout);
    int leitura = lerLinha(stdin, nome, sizeof nome);
    if (!leitura) return 0;
    if (leitura < 0 || !inteiro(nome, 2, &opcao)) {
      puts("Escolha 1, 2 ou 0. A leitura continua aqui.");
      continue;
    }
    if (opcao == 0) return 0;
    if (opcao == 1) {
      int ok = lerAFN(a);
      descartarLinha();
      if (ok && validoAFN(a)) return 1;
      if (feof(stdin)) return 0;
      puts("Dados invalidos. Escolha novamente como informar este automato.");
      continue;
    }
    printf("Exemplo: exemplo_interseccao_afn_m%d.txt ou exemplo_leitura.json\n", numero);
    for (;;) {
      printf("Arquivo de M%d (0 = cancelar): ", numero);
      fflush(stdout);
      leitura = lerLinha(stdin, nome, sizeof nome);
      if (!leitura) return 0;
      if (leitura < 0) { puts("Caminho muito longo. Tente novamente."); continue; }
      char *caminho = nome;
      while (isspace((unsigned char)*caminho)) ++caminho;
      size_t n = strlen(caminho);
      while (n && isspace((unsigned char)caminho[n - 1])) caminho[--n] = 0;
      if (n >= 2 && ((caminho[0] == '"' && caminho[n - 1] == '"') ||
                     (caminho[0] == '\'' && caminho[n - 1] == '\''))) {
        caminho[n - 1] = 0;
        ++caminho;
      }
      if (!strcmp(caminho, "0")) return 0;
      if (!*caminho) { puts("Nenhum arquivo informado. Digite o caminho e pressione ENTER."); continue; }
      if (strstr(caminho, ".json") != NULL) {
        if (lerAFNJson(caminho, a, numero) && validoAFN(a)) {
          printf("M%d carregado com sucesso do JSON: %d estados e %d simbolos.\n", numero, a->n, a->m);
          return 1;
        }
      } else if (lerArquivo(caminho, a)) {
        printf("M%d carregado com sucesso: %d estados e %d simbolos.\n", numero, a->n, a->m);
        return 1;
      }
      puts("Nao foi possivel carregar este AF. Confira o caminho/formato e tente novamente.");
    }
  }
}

/*
 * Ponto de entrada chamado pelo case 7 do menu principal.
 * Carrega os operandos, prepara os AFDs, calcula o produto e oferece testes e exportacao.
 * Guarda os AFDs determinados para mostrar etapas e comparar as palavras com o resultado.
 */
void menuInterseccaoAutomatos(void) {
  AFN a1, a2, equivalente = {0};
  AFD d1, d2, resultado, minimo;
  /* O menu principal usa scanf: consumir apenas o restante dessa linha uma vez. */
  descartarLinha();
  puts("\n=== INTERSECCAO DE DOIS AFs (AFN/AFD, SEM LAMBDA) ===");
  puts("Vamos encontrar as palavras que os dois automatos aceitam em comum.");

  puts("\nComo deseja informar os automatos para a interseccao?");
  puts("1 - Ler ambos de um unico arquivo .json (ex: exemplo_leitura.json)");
  puts("2 - Informar AF 1 e AF 2 separadamente (teclado / .txt / .json)");
  printf("Opcao [padrao: 1]: ");

  char linha_opcao[256];
  int modo = 1;
  if (lerLinha(stdin, linha_opcao, sizeof linha_opcao) && linha_opcao[0]) {
    inteiro(linha_opcao, 2, &modo);
  }
  if (modo != 1 && modo != 2) modo = 1;

  int carregado = 0;
  if (modo == 1) {
    char caminho_json[1024];
    printf("Nome do arquivo .json (ex: exemplo_leitura.json): ");
    fflush(stdout);
    if (lerLinha(stdin, caminho_json, sizeof caminho_json) && caminho_json[0]) {
      char *p = caminho_json;
      while (isspace((unsigned char)*p)) ++p;
      size_t n = strlen(p);
      while (n && isspace((unsigned char)p[n - 1])) p[--n] = 0;
      if (n >= 2 && ((p[0] == '"' && p[n - 1] == '"') || (p[0] == '\'' && p[n - 1] == '\''))) {
        p[n - 1] = 0;
        ++p;
      }
      if (lerDoisAFNsJson(p, &a1, &a2) && validoAFN(&a1) && validoAFN(&a2)) {
        printf("M1 carregado (%d estados, %d simbolos) e M2 carregado (%d estados, %d simbolos).\n",
               a1.n, a1.m, a2.n, a2.m);
        carregado = 1;
      } else {
        puts("Falha ao carregar os 2 automatos do JSON informado.");
      }
    }
  } else {
    carregado = lerEntrada(1, &a1) && lerEntrada(2, &a2);
  }

  if (!carregado) {
    puts("Operacao cancelada ou entrada invalida. Retornando ao menu.");
    return;
  }
  /* A determinização transforma conjuntos de estados em estados do AFD.
   * Completar as transicoes explicita o poco antes de montar os pares. */
  if (!determinizarAFNCompleto(&a1, &d1) || !determinizarAFNCompleto(&a2, &d2) ||
      !intersectarAFDs(&d1, &d2, &resultado)) {
    printf("Interseccao excede os limites: %d estados / %d simbolos.\n",
           MAX_ESTADOS, MAX_SIMBOLOS);
    return;
  }
  puts("\n--- INTERSECCAO: L(M1) & L(M2) ---"); imprimirAFD(&resultado);
  int finais = 0;
  for (int i = 0; i < resultado.n; ++i) finais += !!resultado.final[i];
  if (!finais) puts("Linguagem vazia: nenhum estado final alcancavel.");
  /* As versoes equivalente e minimizada sao alternativas de exibicao/exportacao. */
  int tem_afn = converterAFDparaAFN(&resultado, &equivalente);
  int tem_minimo = minimizarAFD(&resultado, &minimo);
  for (;;) {
    int op;
    char linha[1024];
    puts("\nOpcoes adicionais:");
    puts("1 - Testar palavras em M1, M2 e na Interseccao");
    puts("2 - Salvar AFD Interseccao (.txt / .json)");
    puts("3 - Salvar AFN Interseccao equivalente (.txt / .json)");
    puts("4 - Salvar AFD Interseccao minimizado (.txt / .json)");
    puts("5 - Ver etapas da construcao");
    puts("6 - Salvar M1 (AFN original) (.txt / .json)");
    puts("7 - Salvar M2 (AFN original) (.txt / .json)");
    puts("0 - Voltar ao menu principal");
    printf("Escolha: ");
    int leitura = lerLinha(stdin, linha, sizeof linha);
    if (!leitura) return;
    if (leitura < 0 || !inteiro(linha, 7, &op)) { puts("Opcao invalida."); continue; }
    if (!op) return;
    if (op == 5) {
      puts("\n--- 1) AF ORIGINAL M1 ---"); imprimirAFN(&a1);
      puts("\n--- 2) AF ORIGINAL M2 ---"); imprimirAFN(&a2);
      puts("\n--- 3) AFD M1 DETERMINIZADO E COMPLETO ---"); imprimirAFD(&d1);
      puts("\n--- 4) AFD M2 DETERMINIZADO E COMPLETO ---"); imprimirAFD(&d2);
      if (tem_afn) {
        puts("\n--- AFN INTERSECCAO EQUIVALENTE ---"); imprimirAFN(&equivalente);
      } else puts("AFN equivalente indisponivel: resultado excede 64 estados.");
      if (tem_minimo) {
        puts("\n--- AFD INTERSECCAO MINIMIZADO (MOORE) ---"); imprimirAFD(&minimo);
      }
      continue;
    }
    if (op == 1) {
      puts("Digite uma palavra (ENTER ou '_' = vazia; 'fim' = voltar).");
      puts("Use '=' antes de uma palavra literal reservada, por exemplo '=fim' ou '=_'.");
      for (;;) {
        printf("Palavra: ");
        leitura = lerLinha(stdin, linha, sizeof linha);
        if (!leitura) return;
        if (leitura < 0) { puts("Palavra muito longa (maximo 1022 caracteres)."); continue; }
        if (!strcmp(linha, "fim")) break;
        char *w = linha;
        if (*w == '=') ++w;
        else if (!strcmp(w, "_") || !strcmp(w, "lambda") || !strcmp(w, "vazio")) *w = 0;
        /* As tres simulacoes recebem a mesma palavra. A interseccao deve coincidir com r1 E r2. */
        int r1 = simularPalavraAFD(&d1, w), r2 = simularPalavraAFD(&d2, w);
        int ri = simularPalavraAFD(&resultado, w);
        printf("-> Palavra \"%s\":\n", *w ? w : "<vazia>");
        printf("   M1: %s\n", r1 == 1 ? "ACEITA" : "REJEITADA");
        printf("   M2: %s\n", r2 == 1 ? "ACEITA" : "REJEITADA");
        printf("   Interseccao: %s\n", ri < 0 ? "SIMBOLO FORA DO ALFABETO" : ri ? "ACEITA" : "REJEITADA");
        if (ri >= 0) printf("   Consistencia: %s\n", ri == (r1 == 1 && r2 == 1) ? "CORRETO (M1 E M2)" : "FALHA");
        /* Simbolo ausente em um operando representa rejeicao nesse operando. */
      }
    } else {
      if (op == 3 && !tem_afn) { puts("AFN indisponivel: limite de 64 estados."); continue; }
      if (op == 4 && !tem_minimo) { puts("AFD minimizado indisponivel."); continue; }
      int eh_afn = (op == 3 || op == 6 || op == 7);
      const AFN *salvar_afn = (op == 6) ? &a1 : (op == 7) ? &a2 : &equivalente;
      /* A escolha 4 aponta para a versao minimizada; as demais usam o produto. */
      const AFD *salvar = op == 4 ? &minimo : &resultado;
      if (!eh_afn && salvar->n >= MAX_ESTADOS) {
        puts("Leitor AFD do projeto aceita ate 99 estados. Tente salvar o minimizado (4).");
        continue;
      }
      puts(eh_afn ? "\nDeseja exportar este AFN?" : "\nDeseja exportar este AFD?");
      puts("1 - Exportar como .txt\n2 - Exportar como .json\n3 - Exportar como .txt e .json\n0 - Nao exportar");
      printf("Opcao: ");
      int formato;
      if (lerLinha(stdin, linha, sizeof linha) != 1) { if (feof(stdin)) return; continue; }
      if (!inteiro(linha, 3, &formato)) { puts("Opcao invalida."); continue; }
      if (!formato) continue;
      printf("Nome base do arquivo (sem aspas; ENTER para cancelar): ");
      if (lerLinha(stdin, linha, sizeof linha) != 1) { if (feof(stdin)) return; continue; }
      if (!linha[0]) continue;
      char *extensao = strrchr(linha, '.');
      if (extensao && (!strcmp(extensao, ".txt") || !strcmp(extensao, ".json"))) *extensao = 0;
      if (!linha[0]) continue;
      /* No modo ambos, cada formato e gravado com sua propria extensao. */
      for (int tipo = 1; tipo <= 2; ++tipo) {
        if (formato != 3 && formato != tipo) continue;
        char caminho[1030];
        snprintf(caminho, sizeof caminho, "%s%s", linha, tipo == 1 ? ".txt" : ".json");
        FILE *existente = fopen(caminho, "r");
        if (existente) {
          fclose(existente);
          printf("Arquivo '%s' ja existe. Escolha outro nome.\n", caminho);
          continue;
        }
        int ok;
        if (tipo == 2)
          ok = eh_afn ? exportarAFNParaJson(caminho, salvar_afn, "automato1", NULL) : exportarAFDParaJson(caminho, salvar, "automato1", NULL);
        else
          ok = eh_afn ? salvarAFNEmArquivo(caminho, salvar_afn) : salvarAFDEmArquivo(caminho, salvar);
        if (ok) printf("Resultado salvo em '%s'.\n", caminho);
      }

    }
  }
}
