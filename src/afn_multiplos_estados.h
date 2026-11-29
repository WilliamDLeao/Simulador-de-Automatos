#ifndef AFN_MULTIPLOS_ESTADOS_H
#define AFN_MULTIPLOS_ESTADOS_H

/* ==========================================================================
   afn_multiplos_estados.h - Conversao de AFN com multiplos estados iniciais
   (e opcionalmente multiplos finais) para AFN-lambda com inicial unico.

   Ideia formal:
   - Um AFN generalizado com conjunto de estados iniciais I = {q_i1, q_i2, ...}
     e convertido para um AFN-lambda equivalente criando um novo estado inicial
     unico q_ini e adicionando transicoes lambda: q_ini --lambda--> q para todo
     q em I.
   - Opcionalmente, caso o usuario queira tambem um unico estado final, cria-se
     um novo estado q_fim e adicionam-se transicoes lambda q --lambda--> q_fim
     a partir de cada antigo estado final, que deixa de ser final.
   ========================================================================== */

#include "afd.h"
#include <stdint.h>

#define MAX_AFN_ME_ESTADOS 64
#define SIMBOLO_LAMBDA 'l'

/* Estrutura de AFN com suporte a multiplos estados iniciais e finais */
typedef struct {
  int n;                                       /* Quantidade de estados (0 .. n-1) */
  int m;                                       /* Tamanho do alfabeto */
  char alfabeto[MAX_SIMBOLOS];                 /* Simbolos do alfabeto */
  int qtd_iniciais;                            /* Quantidade de estados iniciais */
  int inicial[MAX_ESTADOS];                    /* inicial[i] = 1 se 'i' e inicial */
  uint64_t iniciais_mask;                      /* Mascara de bits dos estados iniciais */
  int qtd_finais;                              /* Quantidade de estados finais */
  int final[MAX_ESTADOS];                      /* final[i] = 1 se 'i' e final */
  uint64_t finais_mask;                        /* Mascara de bits dos estados finais */
  uint64_t trans[MAX_ESTADOS][MAX_SIMBOLOS];   /* trans[origem][simbolo] = destinos */
  uint64_t trans_lambda[MAX_ESTADOS];          /* trans_lambda[origem] = destinos via lambda */
} AFNMultiplo;

/* Estrutura de AFN resultante com transicoes lambda e estado inicial unico */
typedef struct {
  int n;                                       /* Quantidade de estados (0 .. n-1) */
  int m;                                       /* Tamanho do alfabeto */
  char alfabeto[MAX_SIMBOLOS];                 /* Simbolos do alfabeto */
  int inicial;                                 /* Estado inicial unico */
  int qtd_finais;                              /* Quantidade de estados finais */
  int final[MAX_ESTADOS];                      /* final[i] = 1 se 'i' e final */
  uint64_t finais_mask;                        /* Mascara de bits dos estados finais */
  uint64_t trans[MAX_ESTADOS][MAX_SIMBOLOS];   /* trans[origem][simbolo] = destinos */
  uint64_t trans_lambda[MAX_ESTADOS];          /* trans_lambda[origem] = destinos via lambda */
} AFNLambda;

/* Le um AFN com multiplos estados interativamente via teclado.
   Solicita quantidade de estados, alfabeto (sem 'l'/'L'), conjunto de estados
   iniciais, conjunto de estados finais e transicoes, preenchendo vetores e
   mascaras de bits. Retorna 1 em sucesso ou 0 se algum dado for invalido. */
int lerAFNMultiplo(AFNMultiplo *a);

/* Carrega um AFN com multiplos estados de um arquivo '.txt' (ou '.json',
   delegando para lerAFNMultiploJson). Ignora comentarios (# ou //) e linhas
   vazias; aceita 1 ou multiplos iniciais e lista de transicoes ate EOF.
   Retorna 1 em sucesso ou 0 em caso de erro de abertura/formato. */
int lerAFNMultiploArquivo(const char *nome, AFNMultiplo *a);

/* Exibe no terminal a definicao do AFNMultiplo: estados, alfabeto, conjunto
   de estados iniciais, finais e todas as transicoes por simbolo e lambda. */
void imprimirAFNMultiplo(const AFNMultiplo *a);

/* Exibe no terminal a definicao do AFNLambda convertido: estados, alfabeto,
   estado inicial unico, estados finais e transicoes por simbolo e lambda. */
void imprimirAFNLambda(const AFNLambda *a);

/* Salva o AFNLambda convertido em arquivo '.txt' no formato compativel com
   o leitor do modulo afn_lambda (Opcao 2). Grava dimensoes, alfabeto, inicial
   unico, finais, total de transicoes e cada tripla origem-simbolo-destino.
   Retorna 1 em sucesso ou 0 se nao conseguir criar o arquivo. */
int salvarAFNLambdaArquivo(const char *nome, const AFNLambda *a);

/* Converte um AFN com multiplos estados iniciais para um AFN-lambda com
   estado inicial unico:
   1. Copia estados, alfabeto, finais e todas as transicoes originais;
   2. Cria um novo estado inicial unico (novo_ini) e liga-o via transicao
      lambda a cada estado inicial original;
   3. Se unificar_finais != 0 e houver finais, cria um novo estado final unico
      (novo_fim), adiciona transicoes lambda dos antigos finais para ele e
      transfere a marcacao de aceitacao exclusivamente para novo_fim.
   Retorna 1 em caso de sucesso, 0 se exceder o limite de MAX_ESTADOS. */
int converterMultiplosParaLambda(const AFNMultiplo *entrada, AFNLambda *saida, int unificar_finais);

/* Menu interativo do modulo (Opcao 1 do menu principal): permite ler o AFN
   (teclado, .txt ou .json), escolher o modo de unificacao, executar a
   conversao, exibir antes/depois e salvar o AFN-lambda em arquivo .txt. */
void menuAFNMultiplosParaLambda(void);

#endif
