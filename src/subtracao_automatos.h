#ifndef SUBTRACAO_AUTOMATOS_H
#define SUBTRACAO_AUTOMATOS_H

/* ==========================================================================
   subtracao_automatos.h - interface da Subtracao de Automatos (opcao 8)

   Calcula L(M1) - L(M2) = { w : M1 aceita w E M2 NAO aceita w }.

   Duas camadas:
   - subtrairAFDs  : nucleo. Opera sobre AFDs (produto cartesiano).
   - subtrairAFNs  : fachada. Aceita qualquer AF (AFD, AFN, varios estados
                     iniciais, transicoes lambda), determiniza e chama o nucleo.

   Todas as funcoes de calculo seguem o mesmo contrato: retornam 1 em sucesso
   e 0 em erro, e em erro NAO modificam a saida.
   ========================================================================== */

#include "afd.h"
#include "afn_multiplos_estados.h"

/* Subtracao de dois AFDs: L(a1) - L(a2), via produto cartesiano.
   Um par (p, q) e de aceitacao se p in F1 E q NAO in F2.
   - Aceita AFDs parciais (transicao -1 = poco implicito) e alfabetos
     diferentes (usa a uniao dos alfabetos).
   - Valida as duas entradas com validarAFD.
   - Retorna 1 em sucesso; 0 se alguma entrada for invalida ou se o limite de
     MAX_ESTADOS estados (produto) / MAX_SIMBOLOS simbolos (alfabeto unificado)
     for excedido. Em erro, 'saida' permanece intacta.
   - Permite saida == a1 ou saida == a2. */
int subtrairAFDs(const AFD *a1, const AFD *a2, AFD *saida);

/* Valida um AF generico (AFN com varios estados iniciais e transicoes lambda):
   quantidade de estados (1..64), alfabeto (1..26 simbolos visiveis, sem
   repeticao), pelo menos 1 estado inicial, iniciais/finais/destinos dentro do
   intervalo e mascaras de bits coerentes com os vetores inicial[]/final[].
   Retorna NULL se ok, ou a mensagem do erro. */
const char *validarAFNMultiplo(const AFNMultiplo *a);

/* Determiniza um AF generico (varios iniciais + lambda) por construcao de
   subconjuntos. O AFD gerado pode ser PARCIAL: o subconjunto vazio nao vira
   estado, a transicao fica -1 (poco implicito).
   Retorna 1 se ok; 0 se a entrada for invalida ou se passar de MAX_ESTADOS
   subconjuntos. Em erro, 'saida' permanece intacta. */
int determinizarAFNMultiplo(const AFNMultiplo *a, AFD *saida);

/* Subtracao de dois AFs quaisquer (AFD, AFN, varios iniciais, lambda):
   determiniza os dois e chama subtrairAFDs. Mesmas garantias de retorno. */
int subtrairAFNs(const AFNMultiplo *a1, const AFNMultiplo *a2, AFD *saida);

/* Menu interativo da subtracao de automatos (Opcao 8 do menu principal):
   le os dois AFs, calcula, mostra as etapas, minimiza e oferece exportacao. */
void menuSubtracaoAutomatos(void);

#endif