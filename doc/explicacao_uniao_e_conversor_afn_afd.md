# Documentação: União de Autômatos e Conversor AFN para AFD

Este documento apresenta uma explicação simples e didática sobre o funcionamento teórico e prático de dois módulos centrais do Simulador de Autômatos:
1. **União de Autômatos Finitos Determinísticos (AFD)**
2. **Conversor de Autômato Finito Não-Determinístico (AFN) para AFD**

---

## 1. União de Autômatos (AFDs)

### O que faz?
A união de dois autômatos $M_1$ e $M_2$ gera um novo autômato $M$ cuja linguagem aceita é:
$$L(M) = L(M_1) \cup L(M_2)$$
Ou seja, uma palavra $w$ é **aceita** pela união se for aceita por $M_1$ **OU** se for aceita por $M_2$.

### Como funciona no algoritmo?
O algoritmo implementado em `src/uniao_automatos.c` utiliza o método do **Produto Cartesiano de Estados**:

1. **Alfabeto Unificado:** O alfabeto do novo autômato é a união dos alfabetos $\Sigma = \Sigma_1 \cup \Sigma_2$.
2. **Pares de Estados:** Cada estado do novo autômato é um par $(p, q)$, onde:
   - $p$ é o estado no autômato $M_1$.
   - $q$ é o estado no autômato $M_2$.
3. **Estado Inicial:** É o par formado pelos estados iniciais: $(q_{0,1}, q_{0,2})$.
4. **Critério de Aceitação (Finais):**
   - Um par $(p, q)$ é **final** se $p$ for final em $M_1$ **OU** $q$ for final em $M_2$.
5. **Busca em Largura (BFS):**
   - Para não gerar estados inalcançáveis, o algoritmo usa uma fila (BFS) partindo do par inicial e descobrindo novos pares conforme transita pelos símbolos.
6. **Estado Poço (Morto):** Se um autômato não define transição para certo símbolo, ele é considerado no estado de erro/morto.
7. **Minimização:** Ao final da união, o simulador roda automaticamente a minimização de AFD para unificar estados equivalentes redundantes.

### Exemplo de Teste Prático
* **Arquivo 1:** `exemplo_uniao_m1.txt`
  * Reconhece palavras que **começam com 'a'**.
* **Arquivo 2:** `exemplo_uniao_m2.txt`
  * Reconhece palavras que **terminam com 'b'**.
* **Resultado:**
  * O AFD união aceita palavras que começam com 'a' (ex: `a`, `aa`, `ab`) **OU** terminam com 'b' (ex: `b`, `bb`, `ab`).
  * Não aceita palavras como `ba` ou `bba` (não começam com 'a' e não terminam com 'b').

---

## 2. Conversor de AFN para AFD

### O que faz?
Converte qualquer AFN (Autômato Finito Não-Determinístico sem transições $\lambda$) em um AFD (Autômato Finito Determinístico) equivalente que reconhece exatamente a mesma linguagem:
$$L(AFD) = L(AFN)$$

### Como funciona no algoritmo?
O algoritmo implementado em `src/conversor_AFN_para_AFD.c` utiliza a clássica **Construção de Subconjuntos (Subset / Powerset Construction)**:

1. **Estados são Subconjuntos:**
   - No AFN, ao ler um símbolo, podemos estar em vários estados ao mesmo tempo.
   - No AFD, cada estado único representa um **conjunto de estados** do AFN (ex: o estado $q_1$ do AFD pode representar o conjunto $\{q_0, q_1\}$ do AFN).
2. **Representação por Bitmask:**
   - Cada estado do AFN corresponde a um bit em um inteiro de 64 bits (`uint64_t`). A presença de estados no subconjunto é verificada e manipulada com operações bitwise (`|` e `&`), tornando a execução rápida e eficiente.
3. **Estado Inicial:**
   - É o conjunto contendo apenas o estado inicial do AFN: $\{q_0\}$.
4. **Cálculo das Transições:**
   - Para um subconjunto $S$ e um símbolo $a$:
     $$\delta_{AFD}(S, a) = \bigcup_{p \in S} \delta_{AFN}(p, a)$$
5. **Critério de Estados Finais:**
   - Um estado do AFD (subconjunto $S$) é marcado como final se contiver **pelo menos um** estado final do AFN ($S \cap F_{AFN} \neq \emptyset$).

### Exemplo de Teste Prático
* **Arquivo:** `exemplo_afn_ab.txt`
  * Estados do AFN: $\{q_0, q_1, q_2\}$, inicial $q_0$, final $\{q_2\}$.
  * Transições com não-determinismo: $\delta(q_0, a) = \{q_0, q_1\}$.
  * **Linguagem:** Palavras que terminam com a sequência `"ab"`.
* **Resultado da Conversão:**
  * Estado $0$ do AFD: representa $\{q_0\}$
  * Estado $1$ do AFD: representa $\{q_0, q_1\}$
  * Estado $2$ do AFD: representa $\{q_0, q_2\}$ (**Final**, pois contém $q_2$)
  * Transições geradas determinísticas:
    * $\delta(q_0, a) = q_1, \quad \delta(q_0, b) = q_0$
    * $\delta(q_1, a) = q_1, \quad \delta(q_1, b) = q_2$
    * $\delta(q_2, a) = q_1, \quad \delta(q_2, b) = q_0$

---

## 3. Guia Rápido de Execução no Terminal

### Para compilar o projeto:
```bash
make
```

### Para testar a União:
1. Execute `./exe`.
2. Escolha a opção `6` (**União de automatos**).
3. Escolha a opção `2` (**Informar AFD 1 e AFD 2 separadamente**).
4. Para o AFD 1: escolha `2` (arquivo `.txt`) e digite `exemplo_uniao_m1.txt`.
5. Para o AFD 2: escolha `2` (arquivo `.txt`) e digite `exemplo_uniao_m2.txt`.
6. O programa exibirá o AFD 1, o AFD 2, o AFD União gerado e o AFD União Minimizado.

### Para testar o Conversor AFN para AFD:
1. Execute `./exe`.
2. Escolha a opção `3` (**Converter AFN para AFD**).
3. Escolha a opção `2` (arquivo `.txt`).
4. Digite `exemplo_afn_ab.txt`.
5. O programa exibirá a tabela do AFN original e a tabela do AFD convertido equivalente.
