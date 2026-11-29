#ifndef EXPORTAR_AUTOMATO_H
#define EXPORTAR_AUTOMATO_H

#include "afd.h"
#include "conversor_AFN_para_AFD.h"
#include "afn_multiplos_estados.h"
#include "json_reader.h"

/* Exporta AFD para arquivo no formato .txt (linguagem pode ser NULL) */
int exportarAFDParaTxt(const char *caminho, const AFD *a, const char *linguagem);

/* Exporta AFD para arquivo no formato .json.
   linguagem: descrição da linguagem reconhecida (pode ser NULL para omitir o campo). */
int exportarAFDParaJson(const char *caminho, const AFD *a, const char *nome_obj, const char *linguagem);

/* Exporta AFN para arquivo no formato .txt (linguagem pode ser NULL) */
int exportarAFNParaTxt(const char *caminho, const AFN *a, const char *linguagem);

/* Exporta AFN para arquivo no formato .json.
   linguagem: descrição da linguagem reconhecida (pode ser NULL para omitir o campo). */
int exportarAFNParaJson(const char *caminho, const AFN *a, const char *nome_obj, const char *linguagem);

/* Exporta AFNMultiplo para arquivo no formato .txt (linguagem pode ser NULL) */
int exportarAFNMultiploParaTxt(const char *caminho, const AFNMultiplo *a, const char *linguagem);

/* Exporta AFNMultiplo para arquivo no formato .json.
   linguagem: descrição da linguagem reconhecida (pode ser NULL para omitir o campo). */
int exportarAFNMultiploParaJson(const char *caminho, const AFNMultiplo *a, const char *nome_obj, const char *linguagem);

/* Exporta dois AFDs em um único arquivo .json (autômato1 e autômato2).
   ling1/ling2: descrições das linguagens (podem ser NULL). */
int exportarDoisAFDsParaJson(const char *caminho, const AFD *a1, const AFD *a2, const char *ling1, const char *ling2);

/* Oferece interativamente ao usuário salvar um AFD nos formatos .txt, .json ou ambos */
void oferecerExportacaoAFD(const AFD *a, const char *sugestao_nome);
void oferecerExportacaoAFDComLinguagem(const AFD *a, const char *sugestao_nome, const char *linguagem);

/* Oferece interativamente ao usuário salvar um AFN nos formatos .txt, .json ou ambos */
void oferecerExportacaoAFN(const AFN *a, const char *sugestao_nome);
void oferecerExportacaoAFNComLinguagem(const AFN *a, const char *sugestao_nome, const char *linguagem);

/* Oferece interativamente ao usuário salvar um AFNMultiplo nos formatos .txt, .json ou ambos */
void oferecerExportacaoAFNMultiplo(const AFNMultiplo *a, const char *sugestao_nome);
void oferecerExportacaoAFNMultiploComLinguagem(const AFNMultiplo *a, const char *sugestao_nome, const char *linguagem);

/* Menu interativo de exportação (Opção do menu principal) */
void menuExportarAutomato(void);

#endif

