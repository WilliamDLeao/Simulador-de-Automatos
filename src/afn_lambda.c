/* Modulo de conversao de AFN-lambda para AFN com alfabeto informado pelo usuario. C11. */
#include "afn_lambda.h"
#include "json_reader.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <stdint.h>
#include <errno.h>
#include <ctype.h>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#endif

#define LIMITE_SIMBOLOS 26

/* Cada celula de finais e delta vale 0 ou 1. A memoria cresce conforme n e m. */
typedef struct {
    int n, m, inicial; /* Quantidade de estados, tamanho do alfabeto e estado inicial. */
    char alfabeto[LIMITE_SIMBOLOS];
    unsigned char *finais;
    /* Matrizes 0..m-1: simbolos do alfabeto; matriz m: lambda. */
    unsigned char *delta;
} Automato;

/* D(a,s,i,j) consulta a seta i --s--> j na posicao (s*n+i)*n+j.
 * A ultima matriz, de indice m, guarda as setas lambda. */
#define D(A,S,I,J) ((A)->delta[((size_t)(S)*(A)->n+(I))*(A)->n+(J)])
/* C(i,j) marca se j pertence ao fecho-lambda de i durante a conversao. */
#define C(I,J) fecho[(size_t)(I)*n+(J)]

/*
 * Devolve os blocos alocados por criar e zera o descritor.
 * free aceita NULL, permitindo limpar tambem uma alocacao que falhou pela metade.
 */
static void liberar(Automato *a) {
    free(a->finais);
    free(a->delta);
    memset(a, 0, sizeof *a);
}

/*
 * Prepara um descritor livre para receber n estados e m simbolos.
 * Reserva n marcacoes de finais e (m+1)*n*n marcacoes de transicoes.
 * calloc inicia tudo em zero. Retorna 1 no sucesso ou 0 se os limites ou a memoria impedirem.
 */
static int criar(Automato *a, int n, int m) {
    memset(a, 0, sizeof *a);
    if (n < 1 || n > 100 || m < 1 || m > LIMITE_SIMBOLOS) return 0;
    if ((size_t)n > SIZE_MAX / (size_t)n / (size_t)(m + 1)) {
        puts("Quantidade de estados grande demais.");
        return 0;
    }
    a->n = n;
    a->m = m;
    a->finais = calloc((size_t)n, 1);
    a->delta = calloc((size_t)(m + 1) * n * n, 1);
    if (!a->finais || !a->delta) {
        puts("Memoria insuficiente.");
        liberar(a);
        return 0;
    }
    return 1;
}

/*
 * Le uma linha inteira do terminal. Retorna 1 na leitura e 0 ao acabar a entrada.
 * Se o texto exceder o buffer, consome o restante e pede uma nova linha.
 * A quebra de linha fica no buffer para o chamador tratar conforme o tipo de dado.
 */
static int linha(char *buf, int tamanho) {
    for (;;) {
        int ch;
        if (!fgets(buf, tamanho, stdin)) return 0;
        if (strchr(buf, '\n') || feof(stdin)) return 1;
        while ((ch = getchar()) != '\n' && ch != EOF) { }
        puts("Linha muito longa. Digite novamente:");
    }
}

/*
 * Mostra a pergunta e converte a resposta com strtol, repetindo entradas invalidas.
 * Aceita um inteiro no intervalo informado e espacos ao final da linha.
 * Grava o numero em *valor apenas no sucesso. Retorna 0 se a entrada acabar.
 */
static int inteiro(const char *mensagem, int minimo, int maximo, int *valor) {
    char buf[256], *fim;
    long x;
    for (;;) {
        printf("%s", mensagem);
        fflush(stdout);
        if (!linha(buf, sizeof buf)) return 0;
        errno = 0;
        x = strtol(buf, &fim, 10);
        if (fim != buf && errno != ERANGE) {
            while (isspace((unsigned char)*fim)) fim++;
            if (*fim == '\0' && x >= minimo && x <= maximo) {
                *valor = (int)x;
                return 1;
            }
        }
        printf("Digite um inteiro entre %d e %d.\n", minimo, maximo);
    }
}

/*
 * Traduz um caractere para o indice da matriz que representa suas transicoes.
 * A letra l minuscula indica lambda e usa a matriz extra de indice m.
 * Retorna -1 quando o caractere nao corresponde a um simbolo cadastrado.
 */
static int indice_simbolo(const Automato *a, char simbolo) {
    if (simbolo == 'l') return a->m;
    for (int i = 0; i < a->m; i++)
        if (a->alfabeto[i] == simbolo) return i;
    return -1;
}

/*
 * Valida e cadastra um unico caractere ASCII visivel na posicao indice.
 * Confere os simbolos ja preenchidos para impedir repeticoes e reserva l para lambda.
 * Retorna 1 ao cadastrar ou 0 para o chamador rejeitar a entrada.
 */
static int adicionar_simbolo(Automato *a, int indice, const char *token) {
    unsigned char c = (unsigned char)token[0];
    if (strlen(token) != 1 || c < 33 || c > 126 || c == 'l') return 0;
    for (int i = 0; i < indice; i++)
        if (a->alfabeto[i] == (char)c) return 0;
    a->alfabeto[indice] = (char)c;
    return 1;
}

/*
 * Monta o automato a partir das respostas digitadas no terminal.
 * Le limites, alfabeto, inicial, finais e cada seta, marcando as celulas de delta.
 * Retorna 1 ao completar o cadastro ou 0 se a leitura/alocacao falhar.
 */
static int cadastrar(Automato *a) {
    int n, m, quantidade, estado, i, origem, destino, simbolo;
    char buf[256];
    if (!inteiro("Quantidade de estados: ", 1, 100, &n)) return 0;
    if (!inteiro("Quantidade de simbolos do alfabeto (1 a 26): ", 1,
                 LIMITE_SIMBOLOS, &m) || !criar(a, n, m)) return 0;
    puts("Informe um simbolo por linha (ASCII visivel, sem repetir; l reservado para lambda).");
    for (i = 0; i < m; i++) {
        for (;;) {
            printf("Simbolo %d: ", i + 1);
            fflush(stdout);
            if (!linha(buf, sizeof buf)) return 0;
            buf[strcspn(buf, "\r\n")] = '\0';
            if (adicionar_simbolo(a, i, buf)) break;
            puts("Simbolo invalido ou repetido. Use um caractere visivel diferente de l.");
        }
    }
    printf("Estados numerados de 0 a %d (q0 a q%d).\n", n-1, n-1);
    if (!inteiro("Estado inicial (numero): ", 0, n-1, &a->inicial) ||
        !inteiro("Quantidade de estados finais: ", 0, n, &quantidade)) return 0;
    for (i = 0; i < quantidade; i++) {
        if (!inteiro("Estado final (numero): ", 0, n-1, &estado)) return 0;
        if (a->finais[estado]) {
            puts("Esse estado ja foi informado. Escolha outro.");
            i--;
        } else a->finais[estado] = 1;
    }
    if (!inteiro("Quantidade de transicoes: ", 0, INT_MAX, &quantidade)) return 0;
    puts("Para cada transicao, informe origem, simbolo e destino separadamente.");
    puts("Use um simbolo do alfabeto ou l (letra L minuscula para lambda).");
    for (i = 0; i < quantidade; i++) {
        printf("\nTransicao %d:\n", i+1);
        if (!inteiro("  Origem (numero): ", 0, n-1, &origem)) return 0;
        for (;;) {
            printf("  Simbolo (ou l para lambda): ");
            fflush(stdout);
            if (!linha(buf, sizeof buf)) return 0;
            buf[strcspn(buf, "\r\n")] = '\0';
            if (strlen(buf) == 1 && indice_simbolo(a, buf[0]) >= 0) break;
            puts("Simbolo fora do alfabeto. Use um simbolo cadastrado ou l.");
        }
        simbolo = indice_simbolo(a, buf[0]);
        if (!inteiro("  Destino (numero): ", 0, n-1, &destino)) return 0;
        D(a, simbolo, origem, destino) = 1;
    }
    return 1;
}

/*
 * Le um token do TXT e verifica se todo o token representa um numero permitido.
 * Usa um limite de leitura e strtol para rejeitar textos como 2abc ou valores fora da faixa.
 * Retorna 1 e preenche *valor no sucesso, ou 0 para interromper a leitura do arquivo.
 */
static void pular_comentarios_arquivo(FILE *f) {
    int ch;
    for (;;) {
        while ((ch = fgetc(f)) != EOF && isspace((unsigned char)ch)) { }
        if (ch == EOF) return;
        if (ch == '#') {
            while ((ch = fgetc(f)) != EOF && ch != '\n') { }
            continue;
        }
        if (ch == '/') {
            int prox = fgetc(f);
            if (prox == '/') {
                while ((ch = fgetc(f)) != EOF && ch != '\n') { }
                continue;
            }
            if (prox != EOF) ungetc(prox, f);
        }
        ungetc(ch, f);
        return;
    }
}

static int numero_arquivo(FILE *f, int minimo, int maximo, int *valor) {
    char token[128], *fim;
    long x;
    pular_comentarios_arquivo(f);
    if (fscanf(f, "%127s", token) != 1) return 0;
    errno = 0;
    x = strtol(token, &fim, 10);
    if (fim == token || *fim || errno == ERANGE || x < minimo || x > maximo)
        return 0;
    *valor = (int)x;
    return 1;
}

/*
 * Adapta a estrutura do leitor JSON para as matrizes usadas neste modulo.
 * Usa o primeiro inicial informado, ou zero quando a lista de iniciais esta vazia.
 * Copia finais e arestas com indices validos. O tratamento inicial do JSON vem de json_reader.c.
 * Retorna 1 apos a copia ou 0 se criar nao conseguir preparar o automato.
 */
static int automato_json_para_automato(const AutomatoJson *aj, Automato *a) {
    if (!criar(a, aj->n, aj->m)) return 0;
    memcpy(a->alfabeto, aj->alfabeto, (size_t)aj->m);
    a->inicial = aj->qtd_iniciais > 0 ? aj->iniciais[0] : 0;
    for (int i = 0; i < aj->qtd_finais; i++) {
        int f = aj->finais[i];
        if (f >= 0 && f < a->n) a->finais[f] = 1;
    }
    for (int t = 0; t < aj->qtd_transicoes; t++) {
        int o = aj->transicoes[t].origem;
        int d = aj->transicoes[t].destino;
        if (aj->transicoes[t].is_lambda || aj->transicoes[t].simbolo == 'l' || aj->transicoes[t].simbolo == 'L') {
            if (o >= 0 && o < a->n && d >= 0 && d < a->n) {
                D(a, a->m, o, d) = 1;
            }
        } else {
            int s = indice_simbolo(a, aj->transicoes[t].simbolo);
            if (s >= 0 && o >= 0 && o < a->n && d >= 0 && d < a->n) {
                D(a, s, o, d) = 1;
            }
        }
    }
    return 1;
}

/*
 * Abre o JSON pelo leitor compartilhado e escolhe qual automato sera convertido.
 * Quando ha dois objetos, pergunta se o usuario quer o primeiro ou o segundo.
 * Encaminha o escolhido ao adaptador e retorna seu resultado, 1 ou 0.
 */
static int ler_arquivo_json_caminho(const char *caminho, Automato *a) {
    ArquivoJsonAutomatos arq;
    if (!lerArquivoJson(caminho, &arq)) return 0;
    const AutomatoJson *escolhido = &arq.a1;
    if (arq.qtd_automatos > 1) {
        printf("\nO arquivo contem 2 automatos (1: %s, 2: %s).\n",
               arq.a1.nome[0] ? arq.a1.nome : "automato1",
               arq.a2.nome[0] ? arq.a2.nome : "automato2");
        int op = 1;
        inteiro("Qual deseja carregar? (1 ou 2) [padrao 1]: ", 1, 2, &op);
        escolhido = (op == 2) ? &arq.a2 : &arq.a1;
    }
    return automato_json_para_automato(escolhido, a);
}

/*
 * Recebe o caminho JSON no terminal e retira espacos externos e um par de aspas.
 * Depois delega a abertura e a escolha do automato a ler_arquivo_json_caminho.
 * Retorna 0 se a entrada acabar ou o caminho estiver vazio.
 */
static int ler_arquivo_json(Automato *a) {
    char nome[1024];
    printf("Nome ou caminho do arquivo JSON (ex: exemplo_leitura.json): ");
    fflush(stdout);
    if (!linha(nome, sizeof nome)) return 0;
    nome[strcspn(nome, "\r\n")] = '\0';
    char *caminho = nome;
    while (isspace((unsigned char)*caminho)) ++caminho;
    size_t n = strlen(caminho);
    while (n && isspace((unsigned char)caminho[n - 1])) caminho[--n] = '\0';
    if (n >= 2 && ((caminho[0] == '"' && caminho[n - 1] == '"') ||
                   (caminho[0] == '\'' && caminho[n - 1] == '\''))) {
        caminho[n - 1] = '\0';
        ++caminho;
    }
    if (!*caminho) return 0;
    return ler_arquivo_json_caminho(caminho, a);
}

/*
 * Le o TXT da opcao 2, incluindo a quantidade de transicoes antes das arestas.
 * Valida cada numero antes de acessar as matrizes. O rotulo fim centraliza o fclose.
 * Se o nome contiver .json, encaminha a leitura ao adaptador JSON.
 * Retorna 1 para um arquivo completo ou 0 se encontrar erro de formato ou leitura.
 */
static int ler_arquivo(Automato *a) {
    char nome[1024], simbolo[128];
    int n, m, quantidade, estado, origem, destino, i, ch, ok = 0;
    FILE *f;
    printf("Nome ou caminho do arquivo, ex:(ex_afn_lambda.txt):");
    fflush(stdout);
    if (!linha(nome, sizeof nome)) return 0;
    nome[strcspn(nome, "\r\n")] = '\0';
    if (strstr(nome, ".json") != NULL) {
        return ler_arquivo_json_caminho(nome, a);
    }
    f = fopen(nome, "r");
    if (!f) { perror("Nao foi possivel abrir o arquivo"); return 0; }
    if (!numero_arquivo(f, 1, 100, &n) ||
        !numero_arquivo(f, 1, LIMITE_SIMBOLOS, &m) || !criar(a, n, m)) goto fim;
    for (i = 0; i < m; i++) {
        pular_comentarios_arquivo(f);
        if (fscanf(f, "%127s", simbolo) != 1 || !adicionar_simbolo(a, i, simbolo))
            goto fim;
    }
    if (!numero_arquivo(f, 0, n-1, &a->inicial) ||
        !numero_arquivo(f, 0, n, &quantidade)) goto fim;
    for (i = 0; i < quantidade; i++) {
        if (!numero_arquivo(f, 0, n-1, &estado) || a->finais[estado]) goto fim;
        a->finais[estado] = 1;
    }
    if (!numero_arquivo(f, 0, INT_MAX, &quantidade)) goto fim;
    for (i = 0; i < quantidade; i++) {
        if (!numero_arquivo(f, 0, n-1, &origem)) goto fim;
        pular_comentarios_arquivo(f);
        if (fscanf(f, "%127s", simbolo) != 1 ||
            strlen(simbolo) != 1 || indice_simbolo(a, simbolo[0]) < 0 ||
            !numero_arquivo(f, 0, n-1, &destino)) goto fim;
        D(a, indice_simbolo(a, simbolo[0]),
          origem, destino) = 1;
    }
    while ((ch = fgetc(f)) != EOF)
        if (!isspace((unsigned char)ch)) goto fim;
    ok = !ferror(f);
fim:
    fclose(f);
    if (!ok) puts("Arquivo invalido: confira estados, alfabeto, finais e transicoes. Limite: 100 estados.");
    return ok;
}

/*
 * Imprime os indices marcados em um vetor de zeros e uns, como {q0, q2}.
 * Serve tanto para exibir finais quanto os varios destinos de uma transicao.
 */
static void conjunto(const unsigned char *estados, int n) {
    int i, primeiro = 1;
    printf("{");
    for (i = 0; i < n; i++) if (estados[i]) {
        printf("%sq%d", primeiro ? "" : ", ", i);
        primeiro = 0;
    }
    printf("}");
}

/*
 * Mostra estados, alfabeto, inicial, finais e destinos para cada simbolo.
 * O parametro mostrar_lambda inclui as linhas lambda na exibicao da entrada.
 * conjunto recebe a linha de delta correspondente a cada origem e simbolo.
 */
static void exibir(const Automato *a, int mostrar_lambda) {
    int i, s;
    printf("Quantidade de estados: %d\nEstados: {", a->n);
    for (i = 0; i < a->n; i++) printf("%sq%d", i ? ", " : "", i);
    printf("}\nAlfabeto: {");
    for (s = 0; s < a->m; s++) printf("%s%c", s ? ", " : "", a->alfabeto[s]);
    printf("}\nEstado inicial: q%d\nEstados finais: ", a->inicial);
    conjunto(a->finais, a->n);
    puts("\nTransicoes ({} significa conjunto vazio):");
    for (i = 0; i < a->n; i++) {
        for (s = 0; s < a->m; s++) {
            printf("  delta(q%d, %c) = ", i, a->alfabeto[s]);
            conjunto(&D(a, s, i, 0), a->n);
            putchar('\n');
        }
        if (mostrar_lambda) {
            printf("  delta(q%d, lambda) = ", i);
            conjunto(&D(a, a->m, i, 0), a->n);
            putchar('\n');
        }
    }
}

/*
 * Constroi o AFN equivalente calculando os movimentos lambda antes e depois de cada letra.
 * Primeiro calcula os fechos, depois atualiza os finais e as transicoes comuns.
 * Retorna 1 no sucesso ou 0 se a memoria falhar. A funcao que chama libera os automatos.
 */
static int transformar(const Automato *entrada, Automato *saida) {
    int n = entrada->n, i, j, k, s, p, r;
    unsigned char *fecho, *apos_simbolo;
    if (!criar(saida, n, entrada->m)) return 0;
    /* fecho guarda o alcance lambda; apos_simbolo acumula os destinos de uma letra. */
    fecho = calloc((size_t)n * n, 1);
    apos_simbolo = calloc((size_t)n, 1);
    if (!fecho || !apos_simbolo) {
        puts("Memoria insuficiente para calcular os fechos.");
        free(fecho);
        free(apos_simbolo);
        liberar(saida);
        return 0;
    }
    saida->inicial = entrada->inicial;
    memcpy(saida->alfabeto, entrada->alfabeto, (size_t)entrada->m);
    /* Todo estado alcanca a si mesmo com zero passos. As setas lambda diretas
     * acrescentam os primeiros destinos de cada fecho. */
    for (i = 0; i < n; i++)
        for (j = 0; j < n; j++) C(i,j) = (i == j) || D(entrada,entrada->m,i,j);
    /* Warshall testa cada k como passagem intermediaria. Se i alcanca k e k
     * alcanca j, i tambem alcanca j. A tabela finita resolve inclusive ciclos. */
    for (k = 0; k < n; k++)
        for (i = 0; i < n; i++) if (C(i,k))
            for (j = 0; j < n; j++) if (C(k,j)) C(i,j) = 1;

    for (i = 0; i < n; i++) {
        /* Um final no fecho permite aceitar apos chegar a i, sem ler outra letra. */
        for (p = 0; p < n; p++)
            if (C(i,p) && entrada->finais[p]) saida->finais[i] = 1;
        for (s = 0; s < entrada->m; s++) {
            memset(apos_simbolo, 0, (size_t)n);
            /* Antes de ler s, podemos estar em qualquer p do fecho de i.
             * Apos consumir s, reunimos todos os destinos r encontrados. */
            for (p = 0; p < n; p++) if (C(i,p))
                for (r = 0; r < n; r++)
                    if (D(entrada,s,p,r)) apos_simbolo[r] = 1;
            /* Apos ler s, ainda podemos seguir por lambda. Cada j do fecho
             * de r vira um destino com s no AFN resultante. */
            for (r = 0; r < n; r++) if (apos_simbolo[r])
                for (j = 0; j < n; j++) if (C(r,j)) D(saida,s,i,j) = 1;
        }
    }
    free(fecho);
    free(apos_simbolo);
    return 1;
}

/*
 * Escreve o AFN no formato TXT do grupo, com uma aresta por destino ate o fim do arquivo.
 * Percorre apenas as matrizes dos simbolos, pois a conversao ja incorporou os movimentos lambda.
 * Retorna 1 se a escrita estiver sem erro. O chamador fecha o fluxo e confere fclose.
 */
static int gravar_afn(FILE *arquivo, const Automato *a, int com_lambda) {
    int finais = 0;
    fprintf(arquivo, "%d %d\n", a->n, a->m);
    for (int s = 0; s < a->m; ++s)
        fprintf(arquivo, "%c%c", a->alfabeto[s], s + 1 == a->m ? '\n' : ' ');
    for (int q = 0; q < a->n; ++q) finais += a->finais[q];
    fprintf(arquivo, "%d\n%d", a->inicial, finais);
    for (int q = 0; q < a->n; ++q)
        if (a->finais[q]) fprintf(arquivo, " %d", q);
    fputc('\n', arquivo);
    if (com_lambda) {
        int total = 0;
        for (int q = 0; q < a->n; ++q)
            for (int s = 0; s <= a->m; ++s)
                for (int d = 0; d < a->n; ++d)
                    if (D(a, s, q, d)) total++;
        fprintf(arquivo, "%d\n", total);
    }
    for (int q = 0; q < a->n; ++q) {
        for (int s = 0; s < a->m; ++s)
            for (int d = 0; d < a->n; ++d)
                if (D(a,s,q,d)) fprintf(arquivo, "%d %c %d\n", q, a->alfabeto[s], d);
        if (com_lambda) {
            for (int d = 0; d < a->n; ++d)
                if (D(a, a->m, q, d)) fprintf(arquivo, "%d l %d\n", q, d);
        }
    }
    return !ferror(arquivo);
}


/*
 * Serializa o resultado no objeto automato1, com alfabeto, estados, finais, inicial e transicoes.
 * Usa a representacao dinamica do modulo, que admite ate 100 estados.
 * Escapa aspas e barra invertida nos simbolos e controla as virgulas com primeiro.
 * Retorna 1 se a escrita estiver sem erro. O fechamento do arquivo cabe ao chamador.
 */
static int gravar_json(FILE *arquivo, const Automato *a, int com_lambda) {
    fputs("{\n  \"automato1\": {\n    \"alfabeto\": [", arquivo);
    for (int s = 0; s < a->m; ++s) {
        unsigned char c = (unsigned char)a->alfabeto[s];
        if (s) fputs(", ", arquivo);
        if (c == '"' || c == '\\') fprintf(arquivo, "\"\\%c\"", c);
        else fprintf(arquivo, "\"%c\"", c);
    }
    fputs("],\n    \"estados\": [", arquivo);
    for (int q = 0; q < a->n; ++q)
        fprintf(arquivo, "%s\"Q%d\"", q ? ", " : "", q);
    fputs("],\n    \"estados finais\": [", arquivo);
    int primeiro = 1;
    for (int q = 0; q < a->n; ++q) if (a->finais[q]) {
        fprintf(arquivo, "%s\"Q%d\"", primeiro ? "" : ", ", q);
        primeiro = 0;
    }
    fprintf(arquivo, "],\n    \"estados iniciais\": [\"Q%d\"],\n    \"transições\": [", a->inicial);
    primeiro = 1;
    for (int q = 0; q < a->n; ++q) {
        for (int s = 0; s < a->m; ++s)
            for (int d = 0; d < a->n; ++d) if (D(a,s,q,d)) {
                fprintf(arquivo, "%s\n      [\"Q%d\", \"Q%d\", \"", primeiro ? "" : ",", q, d);
                unsigned char c = (unsigned char)a->alfabeto[s];
                if (c == '"' || c == '\\') fputc('\\', arquivo);
                fputc(c, arquivo);
                fputs("\"]", arquivo);
                primeiro = 0;
            }
        if (com_lambda) {
            for (int d = 0; d < a->n; ++d) if (D(a, a->m, q, d)) {
                fprintf(arquivo, "%s\n      [\"Q%d\", \"Q%d\", \"l\"]", primeiro ? "" : ",", q, d);
                primeiro = 0;
            }
        }
    }
    fputs("\n    ]\n  }\n}\n", arquivo);
    return !ferror(arquivo);
}

/*
 * Cria um arquivo em modo exclusivo. A abertura falha se o nome ja estiver ocupado.
 * No Windows, _open cria o descritor e _fdopen o transforma em FILE*.
 * Retorna o fluxo pronto para escrita ou NULL quando a criacao falha.
 */
static FILE *criar_arquivo_novo(const char *nome) {
#ifdef _WIN32
    int fd = _open(nome, _O_WRONLY | _O_CREAT | _O_EXCL | _O_TEXT,
                   _S_IREAD | _S_IWRITE);
    if (fd < 0) return NULL;
    FILE *arquivo = _fdopen(fd, "w");
    if (!arquivo) { _close(fd); remove(nome); }
    return arquivo;
#else
    return fopen(nome, "wx");
#endif
}

/*
 * Pergunta se o usuario quer TXT, JSON, os dois formatos ou voltar ao menu.
 * Trata uma extensao informada no nome base e chama o gravador de cada formato escolhido.
 * Confere a escrita e o fechamento. Um arquivo incompleto criado aqui e removido em caso de erro.
 */
static void oferecer_exportacao(const Automato *alvo, int com_lambda) {
    int escolha;
    puts(com_lambda ? "\nDeseja exportar este AFN-lambda?" : "\nDeseja exportar este AFN?");
    puts("1 - Exportar como .txt\n2 - Exportar como .json\n3 - Exportar como .txt e .json\n0 - Nao exportar");
    if (!inteiro("Opcao: ", 0, 3, &escolha) || escolha == 0) return;
    char base[1024], nome[1030];
    printf("Nome base do arquivo (ENTER para cancelar): ");
    fflush(stdout);
    if (!linha(base, sizeof base)) return;
    base[strcspn(base, "\r\n")] = 0;
    if (!base[0]) return;
    char *extensao = strrchr(base, '.');
    if (extensao && (!strcmp(extensao, ".txt") || !strcmp(extensao, ".json"))) *extensao = 0;
    if (!base[0]) return;
    for (int formato = 1; formato <= 2; ++formato) {
        if (escolha != 3 && escolha != formato) continue;
        snprintf(nome, sizeof nome, "%s%s", base, formato == 1 ? ".txt" : ".json");
        FILE *arquivo = criar_arquivo_novo(nome);
        if (!arquivo) {
            perror("Nao foi possivel criar o arquivo");
            continue;
        }
        int ok = formato == 1 ? gravar_afn(arquivo, alvo, com_lambda) : gravar_json(arquivo, alvo, com_lambda);
        if (fclose(arquivo) != 0) ok = 0;
        if (ok) printf("Automato salvo em '%s'.\n", nome);
        else {
            remove(nome);
            puts("Falha ao gravar o arquivo.");
        }
    }
}

/*
 * Ponto de entrada chamado pelo case 2 do menu principal.
 * Coordena leitura, conversao, exibicao e exportacao; libera os dois descritores ao final.
 * O calculo das transicoes fica concentrado em transformar.
 */
void transformar_afn_lambda_para_afn(void) {
    Automato entrada = {0}, convertido = {0};
    int opcao, ok;
    puts("\n=== AFN LAMBDA PARA AFN ===");
    puts("1 - Digitar\n2 - Ler arquivo .txt\n3 - Ler arquivo .json\n0 - Voltar");
    if (!inteiro("Opcao: ", 0, 3, &opcao) || opcao == 0) return;
    if (opcao == 1) {
        ok = cadastrar(&entrada);
    } else if (opcao == 2) {
        ok = ler_arquivo(&entrada);
    } else {
        ok = ler_arquivo_json(&entrada);
    }
    if (ok && transformar(&entrada, &convertido)) {
        puts("\n--- AFN original (com lambda) ---");
        exibir(&entrada, 1);
        puts("\n--- AFN resultante (sem lambda) ---");
        exibir(&convertido, 0);
        for (;;) {
            int op_exp;
            puts("\nDeseja exportar algum automato desta operacao?");
            puts("1 - Exportar AFN-lambda original (.txt / .json)");
            puts("2 - Exportar AFN resultante (sem lambda) (.txt / .json)");
            puts("0 - Nao exportar / Voltar");
            if (!inteiro("Opcao: ", 0, 2, &op_exp) || op_exp == 0) break;
            if (op_exp == 1) oferecer_exportacao(&entrada, 1);
            else oferecer_exportacao(&convertido, 0);
        }
    } else {
        printf("\nPressione ENTER para continuar...");
        { char pausa[256]; (void)linha(pausa, sizeof pausa); }
    }
    liberar(&entrada);
    liberar(&convertido);
}
