#ifndef COMPLEMENTO_AFN_H
#define COMPLEMENTO_AFN_H

/* ==========================================================================
   complemento_afn.h - Modulo de complemento formal de AFN (Opcao 9)

   Calcula o automato que reconhece L(M_comp) = Sigma* \ L(M).
   Como em um AFN a simples inversao dos estados finais nao produz o
   complemento (caminhos distintos podem aceitar e rejeitar a mesma palavra),
   o modulo segue o pipeline formal:
     AFN --(1) subconjuntos + estado morto--> AFD completo
         --(2) inverter finais (F' = Q \ F)--> AFD complementar
         --(3) conversao opcional          --> AFN complementar equivalente
   ========================================================================== */

#include "afd.h"
#include "conversor_AFN_para_AFD.h"

/* Determiniza um AFN para AFD equivalente e garante que a funcao de transicao
   seja total (completa).
   Como funciona:
   1. Chama converterAFNparaAFD (construcao de subconjuntos);
   2. Verifica se existe alguma transicao indefinida (delta[i][s] < 0);
   3. Caso exista, adiciona um estado morto/poco nao-final com auto-lacos em
      todos os simbolos e redireciona todas as transicoes ausentes para ele.
   Retorna 1 em caso de sucesso, 0 se o limite de estados for excedido. */
int determinizarAFNCompleto(const AFN *afn, AFD *dfa_completo);

/* Inverte os estados finais de um AFD completo (F' = Q \ F).
   Como funciona: copia a estrutura 'entrada' para 'saida' e troca final[i]
   de 0 para 1 e de 1 para 0 para todos os estados 0 .. n-1.
   Observacao: pressupoe que 'entrada' tenha funcao de transicao total. */
void inverterEstadosFinaisAFD(const AFD *entrada, AFD *saida);

/* Converte um AFD para a estrutura de AFN equivalente (bitmasks de 64 bits).
   Como funciona: copia dimensoes, alfabeto, inicial e finais (preenchendo
   finais_mask), e transforma cada transicao deterministica delta[i][s] >= 0
   na mascara de um unico bit (1ULL << destino).
   Retorna 1 em caso de sucesso, 0 se dfa->n > MAX_AFN_ESTADOS (64). */
int converterAFDparaAFN(const AFD *dfa, AFN *afn);

/* Realiza a operacao de complemento formal do AFN:
   1. Converte o AFN para AFD completo via determinizarAFNCompleto;
   2. Inverte os estados de aceitacao (F' = Q \ F) com inverterEstadosFinaisAFD;
   3. Preenche *afd_comp (se != NULL) e converte para *afn_comp (se != NULL).
   Retorna 1 em caso de sucesso, 0 em caso de erro ou limite excedido. */
int complementarAFN(const AFN *afn, AFD *afd_comp, AFN *afn_comp);

/* Salva um AFD em arquivo .txt no formato padrao do simulador (n m, alfabeto,
   inicial, lista de finais e transicoes definidas). Retorna 1 se ok, 0 se erro. */
int salvarAFDEmArquivo(const char *nome, const AFD *a);

/* Salva um AFN em arquivo .txt no formato padrao do simulador, expandindo
   cada bit ativo nas mascaras de transicao em uma linha 'origem simbolo destino'.
   Retorna 1 se ok, 0 se erro. */
int salvarAFNEmArquivo(const char *nome, const AFN *a);

/* Simula uma palavra em um AFD percorrendo caractere a caractere a partir do
   estado inicial. Ignora '\r' e '\n'.
   Retorna 1 se aceita, 0 se rejeitada (ou sem transicao), -1 se contem simbolo
   fora do alfabeto. */
int simularPalavraAFD(const AFD *a, const char *palavra);

/* Menu interativo da operacao de complemento de AFN (Opcao 9 do menu principal):
   le o AFN (teclado, .txt ou .json), executa todas as etapas do complemento,
   exibe os automatos (incluindo versao minimizada via Moore), permite simular
   palavras comparando original vs complementar e exportar em .txt/.json. */
void menuComplementoAFN(void);

#endif
